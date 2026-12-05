#include "OverlayBuilder.h"

#include <QString>

namespace pcm {

using mapping::MappingType;

namespace {
std::wstring keyText(hid::InputCode c) { return QString::fromStdString(hid::shortName(c)).toStdWString(); }

OverlayItem label(control::NormPoint p, std::wstring text, float ring = 0.f) {
    OverlayItem it;
    it.x = p.x;
    it.y = p.y;
    it.ring = ring;
    it.text = std::move(text);
    return it;
}
}  // namespace

std::vector<OverlayItem> buildOverlay(const mapping::Profile& p) {
    std::vector<OverlayItem> out;
    for (const auto& m : p.mappings) {
        switch (m.type) {
            case MappingType::Tap:
            case MappingType::Swipe:
            case MappingType::Macro:
                if (m.key) out.push_back(label(m.point, keyText(m.key)));
                break;
            case MappingType::RepeatTap:
                if (m.key) out.push_back(label(m.point, keyText(m.key) + L" ×"));  // "F ×" = repeated
                break;
            case MappingType::Joystick: {
                out.push_back(label(m.point, {}, m.radius));
                const struct {
                    hid::InputCode code;
                    float dx, dy;
                } keys[] = {{m.up, 0, -1}, {m.left, -1, 0}, {m.down, 0, 1}, {m.right, 1, 0}};
                for (const auto& k : keys) {
                    if (!k.code) continue;
                    OverlayItem it = label(m.point, keyText(k.code));
                    it.dx = k.dx * m.radius;
                    it.dy = k.dy * m.radius;
                    out.push_back(std::move(it));
                }
                break;
            }
            case MappingType::MouseLook: {
                std::wstring t = L"Ngắm";  // "Ngắm" (aim)
                if (m.hold) t = L"Xoay";  // hold-to-turn camera, e.g. "Xoay RMB"
                const hid::InputCode toggle = m.key ? m.key : p.lockKey;
                if (toggle) t += L" " + keyText(toggle);
                OverlayItem it = label(m.point, t, m.hold ? 0.f : m.radius);
                if (m.hold) it.dy = 0.06f;  // do not cover the aim label at the same anchor
                out.push_back(std::move(it));
                break;
            }
            case MappingType::FreeLook:
            case MappingType::MoveToCursor:
                out.push_back(label(m.point, keyText(m.key), m.radius));
                break;
            case MappingType::SkillCast:
                out.push_back(label(m.point, keyText(m.key), m.radius * 0.6f));
                break;
            case MappingType::Zoom:
                out.push_back(label(m.point, L"Zoom " + keyText(m.key)));
                break;
        }
    }
    return out;
}

}  // namespace pcm
