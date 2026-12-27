// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Printer monitor: job, heads with fans and other readings, filaments, keys. Which pages there are and what is in their
// fields comes with the state of the printer, see PageSpec.
#pragma once
#include "printer_state.h"
#include "core/texts.h"
#include "ui/kit.h"

class PrinterView {
public:
    PrinterView(lv_obj_t* parent, std::function<void()> onSettings);
    ~PrinterView();
    void update();

private:
    struct Tile {
        lv_obj_t *box, *value;
    };
    // The widgets of a page, the places match PageSpec::slot. nullptr = the field is empty
    struct JobPage {
        lv_obj_t *name, *state, *percent, *bar, *thumbImage, *thumbIcon;
        lv_obj_t *value[JOB_SLOTS], *caption[JOB_SLOTS];
    };
    struct ValuePage {
        Tile nozzle[HEAD_SLOTS], reading[2 * READING_SLOTS];
        lv_obj_t *target[HEAD_SLOTS], *goal[2 * READING_SLOTS];
    };
    struct SpoolPage {
        struct {
            lv_obj_t *box, *swatch, *swatchText, *type, *sub, *vendor, *weight;
        } spool[SPOOL_SLOTS];
        lv_obj_t *load, *unload, *rfid;  // only if a spool of this page can be fed
        int selected;                    // number of the spool, counted over all pages
        bool byUser = false;
    };
    struct KeyPage {
        lv_obj_t *button[KEY_SLOTS], *icon[KEY_SLOTS], *text[KEY_SLOTS];
    };
    PrinterState st_;
    uint16_t *thumb_ = nullptr, *zoom_ = nullptr;
    lv_image_dsc_t thumbDsc_ = {}, zoomDsc_ = {};
    uint32_t shownThumb_ = 0, shownNotice_ = 0, lastRefresh_ = 0;
    // The pages are built for this
    std::vector<PageSpec> pages_;
    int nozzles_ = 0, spools_ = 0;
    uint32_t layout_ = 0;
    bool canFeed_ = false;
    Command dialogCmd_ = Command::Pause;

    lv_obj_t *root_, *content_;
    std::unique_ptr<kit::Pager> pager_;
    kit::Dialog dialog_;
    kit::Toast toast_;

    // One entry per page, of which only the one for its type is used
    struct Widgets {
        JobPage job;
        ValuePage values;
        SpoolPage spools;
        KeyPage keys;
    };
    std::vector<Widgets> widgets_;
    lv_obj_t *offline_, *offTitle_, *offText_, *offButton_;

    void buildPages();
    void buildJob(lv_obj_t* p, int index);
    void buildValues(lv_obj_t* p, int index);
    void buildFilaments(lv_obj_t* p, int index);
    void buildKeys(lv_obj_t* p, int index);
    void press(uint8_t slot);
    void updateJob(const PageSpec& spec, JobPage& page);
    void updateJobField(uint8_t slot, bool first, lv_obj_t* value, lv_obj_t* caption);
    void updateValues(const PageSpec& spec, ValuePage& page);
    void updateFilaments(const PageSpec& spec, SpoolPage& page);
    void updateKeys(const PageSpec& spec, KeyPage& page);
    void checkDialog();
    void updateOffline();
    void openZoom();
    void ask(Command cmd, const char* title, const char* text, const char* yes, uint32_t color, const char* file,
             int tool, T started);
};
