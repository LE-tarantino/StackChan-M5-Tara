// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "face_player.h"
#include <memory>
#include <stackchan/avatar/decorators/decorators.h>

using namespace stackchan::avatar;

void FacePlayer::show(Avatar& avatar, const Face& face, bool moveMouth)
{
    avatar.setEmotion(face.emotion);
    Feature& left  = avatar.leftEye();
    Feature& right = avatar.rightEye();
    left.setSize(face.size);
    right.setSize(face.size);
    if (face.leftOpen >= 0) left.setWeight(face.leftOpen);
    if (face.rightOpen >= 0) right.setWeight(face.rightOpen);
    left.setPosition({face.lookX, face.lookY});
    right.setPosition({face.lookX, face.lookY});
    avatar.mouth().setPosition({0, 0});
    avatar.mouth().setRotation(face.mouthTurn < 0 ? 3600 + face.mouthTurn : face.mouthTurn);
    if (moveMouth) avatar.mouth().setWeight(face.mouthOpen);

    if (extra_ >= 0) avatar.removeDecorator(extra_);
    extra_ = -1;
    // After shaking, the eyes belong to that reaction for a few seconds
    if (avatar.isModifyLocked()) return;
    left.setVisible(face.extra != FaceExtra::Dizzy);
    right.setVisible(face.extra != FaceExtra::Dizzy);
    lv_obj_t* screen = lv_screen_active();
    switch (face.extra) {
        case FaceExtra::None: break;
        case FaceExtra::Heart: extra_ = avatar.addDecorator(std::make_unique<HeartDecorator>(screen)); break;
        case FaceExtra::Blush: extra_ = avatar.addDecorator(std::make_unique<ShyDecorator>(screen)); break;
        case FaceExtra::Dizzy: extra_ = avatar.addDecorator(std::make_unique<DizzyDecorator>(screen, 0, 300)); break;
    }
}
