// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "phrase_view.h"
#include "core/secrets.h"
#include "core/sys.h"
#include "core/texts.h"

using namespace kit;

static void forget(std::string& text)
{
    for (volatile char& c : text) c = 0;
    text.clear();
}

PhraseView::PhraseView(lv_obj_t* parent, Mode mode, std::function<void(bool)> done)
    : mode_(mode), done_(std::move(done)), step_(mode == Mode::Create ? Step::Intro : Step::Old)
{
    root_ = box(parent, 0, 0, W, H, BG);
    update();
}

PhraseView::~PhraseView()
{
    forget(old_);
    forget(phrase_);
    toast_.close();
    lv_obj_delete(root_);
}

void PhraseView::go(Step step)
{
    step_    = step;
    pending_ = true;
}

void PhraseView::ask(const char* caption, const char* back, std::function<void()> onBack,
                     std::function<void(const std::string&)> onOk)
{
    keyboard_ = std::make_unique<Keyboard>(root_, Keyboard::Options{caption, back, tr(T::okKey), secrets::MAX_PHRASE},
                                           [this, onBack = std::move(onBack)]() {
                                               toast_.close();
                                               onBack();
                                           },
                                           [this, onOk = std::move(onOk)](const std::string& text) {
                                               toast_.close();
                                               onOk(text);
                                           });
}

void PhraseView::build()
{
    dialog_.close();
    lv_obj_clean(root_);  // before the keyboard, whose keys still point to its texts
    keyboard_.reset();
    switch (step_) {
        case Step::Intro: buildIntro(); break;
        case Step::When: buildWhen(); break;
        case Step::Busy: lv_obj_center(label(root_, &e_f16, TEXT, tr(T::phraseWait))); break;
        case Step::Old:
            ask(tr(canLeave() ? T::phraseOld : T::phraseEnter), canLeave() ? nullptr : tr(T::forgotten),
                [this]() {
                    if (canLeave()) return done_(false);
                    dialog_.open(root_, tr(T::askErase), tr(T::askEraseHint), tr(T::yesDelete), 0xC62828, [this]() {
                        if (!sys::eraseSecrets()) return toast_.show(lv_layer_top(), tr(T::phraseFailed));
                        mode_ = Mode::Create;
                        go(Step::Intro);
                    });
                },
                [this](const std::string& text) {
                    old_ = text;
                    if (mode_ == Mode::Change) return go(Step::New);
                    start(true);
                });
            break;
        case Step::New:
            ask(tr(T::phraseNew), nullptr,
                [this]() { mode_ == Mode::Create ? go(Step::Intro) : done_(false); },
                [this](const std::string& text) {
                    if (text.size() < secrets::MIN_PHRASE) return toast_.show(lv_layer_top(), tr(T::phraseShort));
                    phrase_ = text;
                    go(Step::Repeat);
                });
            break;
        case Step::Repeat:
            ask(tr(T::phraseRepeat), nullptr, [this]() { go(Step::New); },
                [this](const std::string& text) {
                    if (text != phrase_) return toast_.show(lv_layer_top(), tr(T::phraseDiffers));
                    if (mode_ == Mode::Create) return go(Step::When);
                    start(true);
                });
            break;
    }
}

void PhraseView::buildIntro()
{
    line(root_, 14, 14, 292, &e_f20, TEXT, tr(T::phraseTitle));
    lv_obj_t* text = labelAt(root_, 14, 48, &e_f14, TEXT, tr(T::phraseIntro));
    lv_obj_set_width(text, 292);
    textButton(root_, 14, 180, 292, 46, PRIMARY, WHITE, &e_f16, tr(T::phraseEnter), [this]() { go(Step::New); });
}

void PhraseView::buildWhen()
{
    line(root_, 14, 14, 292, &e_f20, TEXT, tr(T::phraseWhen));
    int y = 50;
    for (const bool ask : {true, false}) {
        lv_obj_t* b = button(root_, 14, y, 292, 84, CARD, 12, [this, ask]() { start(ask); });
        line(b, 14, 12, 264, &e_f16, TEXT, tr(ask ? T::phraseAsk : T::phraseAuto));
        lv_obj_t* hint = labelAt(b, 14, 38, &e_f14, TEXT, tr(ask ? T::phraseAskHint : T::phraseAutoHint));
        lv_obj_set_width(hint, 264);
        y += 92;
    }
}

void PhraseView::start(bool askWhenOn)
{
    toast_.close();
    if (mode_ == Mode::Create) sys::phraseCreate(phrase_, askWhenOn);
    if (mode_ == Mode::Unlock) sys::phraseUnlock(old_);
    if (mode_ == Mode::Change) sys::phraseChange(old_, phrase_);
    if (mode_ == Mode::Auto) sys::phraseAskNever(old_);
    go(Step::Busy);
}

void PhraseView::finish()
{
    const bool ok = sys::phraseJob() == sys::PhraseJob::Done;
    forget(old_);
    if (ok) return done_(true);
    toast_.show(lv_layer_top(), tr(mode_ == Mode::Create ? T::phraseFailed : T::phraseWrong));
    go(mode_ == Mode::Create ? Step::When : Step::Old);
}

void PhraseView::update()
{
    if (pending_) {
        pending_ = false;
        build();
        lv_refr_now(nullptr);  // "One moment" should be visible immediately
        return;
    }
    toast_.update();
    if (step_ == Step::Busy && sys::phraseJob() != sys::PhraseJob::Running) finish();
}
