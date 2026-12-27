
/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include <vector>
#include <memory>
#include <functional>

namespace stackchan {

class Poolable {
public:
    virtual ~Poolable() = default;

    // Marks the object for destruction.
    // Usually called by the object itself (for example in its update function).
    void requestDestroy()
    {
        _destroy_requested = true;
    }

    bool isDestroyRequested() const
    {
        return _destroy_requested;
    }

private:
    bool _destroy_requested = false;
};

/**
 * @brief General object pool
 * For cases where the capacity does not matter and the objects manage their own life cycle.
 *
 * @tparam T
 */
template <typename T>
class ObjectPool {
public:
    /**
     * @brief Creates a new object and returns its ID.
     * A free list makes this O(1).
     *
     * @param obj unique pointer to the object
     * @return int ID (index) given to the object
     */
    int create(std::unique_ptr<T> obj)
    {
        // 1. Reuse a free slot if there is one
        if (!_free_indices.empty()) {
            int id = _free_indices.back();
            _free_indices.pop_back();
            _objs[id] = std::move(obj);
            return id;
        }

        // 2. Otherwise append at the end
        _objs.push_back(std::move(obj));
        return (int)_objs.size() - 1;
    }

    /**
     * @brief Returns the object with this ID.
     *
     * @param id object ID
     * @return T* pointer to the object, nullptr if invalid or empty
     */
    T* get(int id)
    {
        if (id < 0 || id >= (int)_objs.size()) {
            return nullptr;
        }
        return static_cast<T*>(_objs[id].get());
    }

    /**
     * @brief Visits all active objects.
     *
     * @param func callback that receives (Object*, ID)
     */
    void forEach(const std::function<void(T*, int)>& func)
    {
        for (int i = 0; i < (int)_objs.size(); ++i) {
            if (_objs[i]) {
                func(static_cast<T*>(_objs[i].get()), i);
            }
        }
    }

    /**
     * @brief Main function for Poolable:
     * checks whether objects have requested their destruction.
     * Call it once per frame (for example at the end of the game loop).
     */
    void cleanup()
    {
        for (int i = 0; i < (int)_objs.size(); ++i) {
            // If the object exists and has requested its destruction
            if (_objs[i] && _objs[i]->isDestroyRequested()) {
                destroy(i);
            }
        }
    }

    /**
     * @brief Destroys the object with this ID and frees its slot.
     *
     * @param id object ID
     * @return true if destroyed, false if invalid or already empty
     */
    bool destroy(int id)
    {
        if (id < 0 || id >= (int)_objs.size()) {
            return false;
        }

        // Do not free it twice
        if (!_objs[id]) {
            return false;
        }

        // Free the memory
        _objs[id].reset();

        // Add the ID to the free list, so that it can be reused right away
        _free_indices.push_back(id);

        return true;
    }

    /**
     * @brief Removes all objects and resets the pool.
     */
    void clear()
    {
        _objs.clear();
        _free_indices.clear();
    }

    /**
     * @brief Total capacity (largest index + 1).
     * Note: this includes empty slots (holes).
     *
     * @return size_t
     */
    size_t size()
    {
        return _objs.size();
    }

    /**
     * @brief Number of objects that are really active.
     *
     * @return size_t
     */
    size_t activeCount()
    {
        return _objs.size() - _free_indices.size();
    }

private:
    std::vector<std::unique_ptr<Poolable>> _objs;
    std::vector<int> _free_indices;
};

/**
 * @brief Ring pool of objects
 * For many objects with a limited number (fixed length).
 * When the pool is full, a new object replaces the oldest one.
 *
 * @tparam T
 */
template <typename T>
class RingObjectPool {
public:
    /**
     * @brief
     * @param capacity maximum capacity of the pool
     */
    explicit RingObjectPool(size_t capacity) : _capacity(capacity), _cursor(0)
    {
        // Allocate all slots in advance, all of them nullptr
        _objs.resize(capacity);
    }

    /**
     * @brief Creates a new object.
     * If the slot is taken, the old object is destroyed immediately (replaced).
     *
     * @param obj unique pointer to the new object
     * @return int ID (index) given to it
     */
    int create(std::unique_ptr<T> obj)
    {
        int id = _cursor;

        // If the slot is taken, assigning the unique_ptr destroys the old object,
        // which is how the oldest one is replaced
        _objs[id] = std::move(obj);

        // Move the cursor, back to 0 beyond the capacity
        _cursor = (_cursor + 1) % _capacity;

        return id;
    }

    /**
     * @brief Returns the object with this ID
     * Note: in a ring pool a new object may have replaced the one with this ID in the meantime.
     *
     * @param id index of the object
     * @return T* pointer to the object, nullptr if the slot is empty
     */
    T* get(int id)
    {
        if (id < 0 || id >= (int)_objs.size()) {
            return nullptr;
        }
        return _objs[id].get();
    }

    /**
     * @brief Visits all active objects
     * Empty slots are skipped (nullptr)
     */
    void forEach(const std::function<void(T*, int)>& func)
    {
        for (int i = 0; i < (int)_objs.size(); ++i) {
            if (_objs[i]) {
                func(_objs[i].get(), i);
            }
        }
    }

    /**
     * @brief Removes the objects that have requested their destruction.
     * For objects that are finished before it is their turn to be replaced (such as a defeated enemy).
     */
    void cleanup()
    {
        for (auto& ptr : _objs) {
            // If the object exists and has requested its destruction
            if (ptr && ptr->isDestroyRequested()) {
                ptr.reset();  // free the memory, the slot becomes empty (nullptr)
            }
        }
    }

    /**
     * @brief Total capacity
     */
    size_t capacity() const
    {
        return _capacity;
    }

    /**
     * @brief Number of objects that are really alive
     */
    size_t activeCount() const
    {
        size_t count = 0;
        for (const auto& ptr : _objs) {
            if (ptr) count++;
        }
        return count;
    }

    /**
     * @brief Empties the whole pool
     */
    void clear()
    {
        for (auto& ptr : _objs) {
            ptr.reset();
        }
        _cursor = 0;  // reset the cursor
    }

private:
    std::vector<std::unique_ptr<T>> _objs;
    size_t _capacity;
    int _cursor;  // current write position
};

}  // namespace stackchan
