#include "loom/m3e/render/svg_path.h"

#include <cctype>
#include <cmath>
#include <cstdlib>
#include <string>

namespace loom::m3e {
namespace {

class Reader {
public:
    explicit Reader(std::string_view s) : s_(s) {}

    void SkipSeparators() {
        while (i_ < s_.size() && (std::isspace(static_cast<unsigned char>(s_[i_])) || s_[i_] == ',')) ++i_;
    }
    [[nodiscard]] bool AtEnd() {
        SkipSeparators();
        return i_ >= s_.size();
    }
    [[nodiscard]] bool AtCommand() {
        SkipSeparators();
        return i_ < s_.size() && std::isalpha(static_cast<unsigned char>(s_[i_])) && s_[i_] != 'e' && s_[i_] != 'E';
    }
    char Command() { return s_[i_++]; }

    /// Numbers may run together: "1.5.5" is 1.5 and .5, "1-2" is 1 and -2.
    bool Number(float& out) {
        SkipSeparators();
        const size_t start = i_;
        if (i_ < s_.size() && (s_[i_] == '+' || s_[i_] == '-')) ++i_;
        bool digits = false, dot = false;
        while (i_ < s_.size()) {
            const char c = s_[i_];
            if (std::isdigit(static_cast<unsigned char>(c))) {
                digits = true;
            } else if (c == '.' && !dot) {
                dot = true;
            } else {
                break;
            }
            ++i_;
        }
        if (digits && i_ < s_.size() && (s_[i_] == 'e' || s_[i_] == 'E')) {
            size_t j = i_ + 1;
            if (j < s_.size() && (s_[j] == '+' || s_[j] == '-')) ++j;
            if (j < s_.size() && std::isdigit(static_cast<unsigned char>(s_[j]))) {
                i_ = j;
                while (i_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[i_]))) ++i_;
            }
        }
        if (!digits) {
            i_ = start;
            return false;
        }
        out = std::strtof(std::string(s_.substr(start, i_ - start)).c_str(), nullptr);
        return true;
    }

    /// Arc flags are single digits and may be packed ("a1 1 0 011 1").
    bool Flag(bool& out) {
        SkipSeparators();
        if (i_ >= s_.size() || (s_[i_] != '0' && s_[i_] != '1')) return false;
        out = s_[i_++] == '1';
        return true;
    }

private:
    std::string_view s_;
    size_t i_ = 0;
};

} // namespace

Microsoft::WRL::ComPtr<ID2D1PathGeometry> BuildSvgPath(ID2D1Factory* factory, std::string_view data) {
    Microsoft::WRL::ComPtr<ID2D1PathGeometry> geometry;
    Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
    if (!factory || FAILED(factory->CreatePathGeometry(&geometry)) || FAILED(geometry->Open(&sink))) return nullptr;
    sink->SetFillMode(D2D1_FILL_MODE_WINDING);

    Reader r(data);
    D2D1_POINT_2F cur{0, 0}, start{0, 0}, last_ctrl{0, 0};
    char prev = 0;
    bool open = false;
    bool ok = true;
    const auto begin = [&] {
        if (!open) {
            sink->BeginFigure(cur, D2D1_FIGURE_BEGIN_FILLED);
            start = cur;
            open = true;
        }
    };
    const auto end = [&](bool closed) {
        if (open) sink->EndFigure(closed ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
        open = false;
    };

    char cmd = 0;
    while (ok && !r.AtEnd()) {
        if (r.AtCommand()) {
            cmd = r.Command();
        } else if (cmd == 0) {
            ok = false;
            break;
        }
        const bool rel = std::islower(static_cast<unsigned char>(cmd)) != 0;
        const char c = static_cast<char>(std::toupper(static_cast<unsigned char>(cmd)));
        const float ox = rel ? cur.x : 0.0f, oy = rel ? cur.y : 0.0f;
        float a[7]{};
        const auto nums = [&](int n) {
            for (int k = 0; k < n; ++k) {
                if (!r.Number(a[k])) return false;
            }
            return true;
        };
        switch (c) {
            case 'M':
                if (!nums(2)) { ok = false; break; }
                end(false);
                cur = {ox + a[0], oy + a[1]};
                begin();
                cmd = rel ? 'l' : 'L';  // further pairs are line-tos
                break;
            case 'L':
                if (!nums(2)) { ok = false; break; }
                begin();
                cur = {ox + a[0], oy + a[1]};
                sink->AddLine(cur);
                break;
            case 'H':
                if (!nums(1)) { ok = false; break; }
                begin();
                cur.x = (rel ? cur.x : 0.0f) + a[0];
                sink->AddLine(cur);
                break;
            case 'V':
                if (!nums(1)) { ok = false; break; }
                begin();
                cur.y = (rel ? cur.y : 0.0f) + a[0];
                sink->AddLine(cur);
                break;
            case 'C':
            case 'S': {
                D2D1_POINT_2F c1;
                if (c == 'C') {
                    if (!nums(6)) { ok = false; break; }
                    c1 = {ox + a[0], oy + a[1]};
                    a[0] = a[2]; a[1] = a[3]; a[2] = a[4]; a[3] = a[5];
                } else {
                    if (!nums(4)) { ok = false; break; }
                    const bool after_curve = prev == 'C' || prev == 'S';
                    c1 = after_curve ? D2D1_POINT_2F{2 * cur.x - last_ctrl.x, 2 * cur.y - last_ctrl.y} : cur;
                }
                begin();
                const D2D1_POINT_2F c2{ox + a[0], oy + a[1]};
                const D2D1_POINT_2F p{ox + a[2], oy + a[3]};
                sink->AddBezier(D2D1::BezierSegment(c1, c2, p));
                last_ctrl = c2;
                cur = p;
                break;
            }
            case 'Q':
            case 'T': {
                D2D1_POINT_2F q;
                if (c == 'Q') {
                    if (!nums(4)) { ok = false; break; }
                    q = {ox + a[0], oy + a[1]};
                    a[0] = a[2]; a[1] = a[3];
                } else {
                    if (!nums(2)) { ok = false; break; }
                    const bool after_quad = prev == 'Q' || prev == 'T';
                    q = after_quad ? D2D1_POINT_2F{2 * cur.x - last_ctrl.x, 2 * cur.y - last_ctrl.y} : cur;
                }
                begin();
                const D2D1_POINT_2F p{ox + a[0], oy + a[1]};
                sink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(q, p));
                last_ctrl = q;
                cur = p;
                break;
            }
            case 'A': {
                bool large = false, sweep = false;
                if (!r.Number(a[0]) || !r.Number(a[1]) || !r.Number(a[2]) || !r.Flag(large) || !r.Flag(sweep) || !r.Number(a[3]) ||
                    !r.Number(a[4])) {
                    ok = false;
                    break;
                }
                begin();
                const D2D1_POINT_2F p{ox + a[3], oy + a[4]};
                if (a[0] == 0.0f || a[1] == 0.0f) {
                    sink->AddLine(p);
                } else {
                    sink->AddArc(D2D1::ArcSegment(p, D2D1::SizeF(std::fabs(a[0]), std::fabs(a[1])), a[2],
                                                  sweep ? D2D1_SWEEP_DIRECTION_CLOCKWISE : D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE,
                                                  large ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL));
                }
                cur = p;
                break;
            }
            case 'Z':
                end(true);
                cur = start;
                break;
            default:
                ok = false;
                break;
        }
        prev = c;
    }
    end(false);
    if (FAILED(sink->Close()) || !ok) return nullptr;
    return geometry;
}

} // namespace loom::m3e
