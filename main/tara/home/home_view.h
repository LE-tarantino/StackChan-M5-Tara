// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Home Assistant: pages with tiles, and the list of the rooms, from which the devices of a room open. A tap switches, a
// long press dims lights.
#pragma once
#include "home_pages.h"
#include "ui/kit.h"
#include "ui/numpad.h"

class HomeView {
public:
    HomeView(lv_obj_t* parent, std::function<void()> onSettings);
    ~HomeView();
    void update();
    void openDimmer(size_t index, const std::string& title);

private:
    struct Room {
        std::string name, floor;
        size_t first, count;  // range in entities_
    };
    std::vector<HomeEntity> entities_;
    std::vector<Room> rooms_;
    std::vector<kit::MenuRow> rows_;  // rooms in the overview, otherwise devices of the open room
    int room_           = -1;         // open room, -1 = overview
    int overviewScroll_ = 0;
    static constexpr int NONE = -2;
    int wantedRoom_   = NONE;  // open with the next update()
    HomeLink link_       = HomeLink::Connecting;
    unsigned generation_ = ~0u;
    uint32_t lastRefresh_ = 0;

    struct Tile {
        lv_obj_t *box, *name, *detail;
        size_t index;               // in entities_
        std::string caption;        // empty = the name from Home Assistant
        lv_obj_t* icon = nullptr;   // only if one was chosen
        int width      = 142;       // of the texts
        int size       = 0;         // in STYLES
    };
    std::vector<Tile> tiles_;  // of all pages
    std::string choice_;       // the pages are built for this
    std::unique_ptr<kit::Pager> pager_;
    lv_obj_t* listPage_ = nullptr;  // page with the list of the rooms, may be missing

    lv_obj_t *root_, *content_, *list_ = nullptr, *message_, *messageText_, *messageButton_;
    lv_obj_t *dimmer_ = nullptr, *dimValue_ = nullptr;
    kit::NumPad pad_;
    int dimPercent_   = 0;
    bool dimPending_  = false;
    uint32_t dimSent_ = 0;
    std::string dimEntity_;
    std::string confirm_;  // gate that waits for the second tap
    uint32_t confirmSince_ = 0;

    void tap(const HomeEntity& e);
    void findRooms();
    void buildPages();
    void buildTiles(lv_obj_t* parent, const HomePage& page);
    void open(int room);
    void build(int scroll);
    lv_obj_t* listArea(int y);
    lv_obj_t* addRow(int y, bool next);
    void buildRooms();
    void buildDevices();
    std::string roomState(const Room& room) const;
    void paint(const HomeEntity& e, const std::string& title, lv_obj_t* box, lv_obj_t* name, lv_obj_t* detail);
    void refresh();
    void sendDim();
};
