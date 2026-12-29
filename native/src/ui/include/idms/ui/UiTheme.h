#ifndef IDMS_UI_THEME_H_
#define IDMS_UI_THEME_H_

#include <afxwin.h>

#include "idms/domain/Entities.h"

namespace idms {
namespace ui {

// Centralized dark industrial SCADA color tokens & GDI font helpers.
namespace ThemeColors {
static const COLORREF kBgWindow     = RGB(30, 34, 42);    // #1E222A
static const COLORREF kBgPanel      = RGB(37, 42, 52);    // #252A34
static const COLORREF kBgSurface    = RGB(44, 50, 63);    // #2C323F
static const COLORREF kBgInput      = RGB(24, 27, 34);    // #181B22
static const COLORREF kBorder       = RGB(56, 63, 76);    // #383F4C
static const COLORREF kTextPrimary  = RGB(229, 233, 240); // #E5E9F0
static const COLORREF kTextMuted    = RGB(142, 152, 170); // #8E98AA
static const COLORREF kAccentBlue   = RGB(59, 130, 246);  // #3B82F6
static const COLORREF kStatusGreen  = RGB(46, 204, 113);  // #2ECC71
static const COLORREF kStatusAmber  = RGB(241, 196, 15);  // #F1C40F
static const COLORREF kStatusRed    = RGB(231, 76, 60);   // #E74C3C
static const COLORREF kStatusCyan   = RGB(56, 189, 248);  // #38BDF8
static const COLORREF kStatusGray   = RGB(120, 130, 145);
}  // namespace ThemeColors

inline COLORREF ColorForDeviceStatus(idms::domain::DeviceStatus status) noexcept {
    switch (status) {
        case idms::domain::DeviceStatus::Online:        return ThemeColors::kStatusGreen;
        case idms::domain::DeviceStatus::Warning:       return ThemeColors::kStatusAmber;
        case idms::domain::DeviceStatus::Fault:         return ThemeColors::kStatusRed;
        case idms::domain::DeviceStatus::Connecting:    return ThemeColors::kStatusCyan;
        case idms::domain::DeviceStatus::Maintenance:   return ThemeColors::kAccentBlue;
        default:                                        return ThemeColors::kStatusGray;
    }
}

inline COLORREF ColorForAlarmSeverity(idms::domain::AlarmSeverity sev) noexcept {
    switch (sev) {
        case idms::domain::AlarmSeverity::Critical: return ThemeColors::kStatusRed;
        case idms::domain::AlarmSeverity::Warning:  return ThemeColors::kStatusAmber;
        case idms::domain::AlarmSeverity::Info:     return ThemeColors::kStatusCyan;
        default:                                    return ThemeColors::kTextMuted;
    }
}

class UiFonts {
public:
    UiFonts() : initialized_(false) {}

    void EnsureCreated(CWnd* refWnd = nullptr) {
        if (initialized_) {
            return;
        }
        int dpi = 96;
        if (refWnd != nullptr && ::IsWindow(refWnd->GetSafeHwnd())) {
            CDC* dc = refWnd->GetDC();
            if (dc != nullptr) {
                dpi = dc->GetDeviceCaps(LOGPIXELSY);
                refWnd->ReleaseDC(dc);
            }
        }
        auto makeFont = [dpi](CFont& font, int ptSize, int weight, LPCTSTR face) {
            const int height = -MulDiv(ptSize, dpi, 72);
            font.CreateFontW(height, 0, 0, 0, weight, FALSE, FALSE, 0,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, face);
        };
        makeFont(body_, 9, FW_NORMAL, L"Segoe UI");
        makeFont(semiBold_, 9, FW_SEMIBOLD, L"Segoe UI");
        makeFont(title_, 13, FW_SEMIBOLD, L"Segoe UI");
        makeFont(kpiValue_, 20, FW_BOLD, L"Segoe UI");
        makeFont(mono_, 9, FW_NORMAL, L"Consolas");
        initialized_ = true;
    }

    CFont& Body() { return body_; }
    CFont& SemiBold() { return semiBold_; }
    CFont& Title() { return title_; }
    CFont& KpiValue() { return kpiValue_; }
    CFont& Mono() { return mono_; }

private:
    bool initialized_;
    CFont body_;
    CFont semiBold_;
    CFont title_;
    CFont kpiValue_;
    CFont mono_;
};

}  // namespace ui
}  // namespace idms

#endif  // IDMS_UI_THEME_H_
