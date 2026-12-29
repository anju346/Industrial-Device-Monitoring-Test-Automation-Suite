#include "idms/ui/LiveChartCtrl.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <limits>
#include <sstream>

#include "idms/core/TimeUtils.h"
#include "idms/ui/StringConvert.h"
#include "idms/ui/UiTheme.h"

namespace idms {
namespace ui {

BEGIN_MESSAGE_MAP(CLiveChartCtrl, CWnd)
    ON_WM_PAINT()
    ON_WM_ERASEBKGND()
    ON_WM_MOUSEMOVE()
    ON_WM_MOUSELEAVE()
    ON_WM_LBUTTONDOWN()
    ON_WM_LBUTTONUP()
    ON_WM_LBUTTONDBLCLK()
    ON_WM_MOUSEWHEEL()
END_MESSAGE_MAP()

CLiveChartCtrl::CLiveChartCtrl()
    : hasWarning_(false),
      warningVal_(0.0),
      hasCritical_(false),
      criticalVal_(0.0),
      yZoomFactor_(1.0),
      yPanOffset_(0.0),
      dragging_(false),
      dragLastPt_(0, 0),
      trackingMouse_(false),
      hasHover_(false),
      hoverPt_(0, 0) {}

BOOL CLiveChartCtrl::CreateChart(CWnd* parent, const CRect& rect, UINT nID) {
    CString cls = AfxRegisterWndClass(
        CS_DBLCLKS | CS_HREDRAW | CS_VREDRAW,
        ::LoadCursorW(nullptr, IDC_CROSS));
    return Create(cls, L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, rect, parent, nID);
}

void CLiveChartCtrl::SetTitle(const std::string& title) {
    title_ = title;
    if (::IsWindow(GetSafeHwnd())) {
        Invalidate(FALSE);
    }
}

void CLiveChartCtrl::SetSeries(const std::vector<ChartSeries>& series) {
    series_ = series;
    if (::IsWindow(GetSafeHwnd())) {
        Invalidate(FALSE);
    }
}

void CLiveChartCtrl::SetThresholds(bool hasWarning, double warningVal,
                                   bool hasCritical, double criticalVal) {
    hasWarning_ = hasWarning;
    warningVal_ = warningVal;
    hasCritical_ = hasCritical;
    criticalVal_ = criticalVal;
    if (::IsWindow(GetSafeHwnd())) {
        Invalidate(FALSE);
    }
}

void CLiveChartCtrl::ResetZoom() {
    yZoomFactor_ = 1.0;
    yPanOffset_ = 0.0;
    if (::IsWindow(GetSafeHwnd())) {
        Invalidate(FALSE);
    }
}

Gdiplus::Color CLiveChartCtrl::ToGdipColor(COLORREF ref, BYTE alpha) {
    return Gdiplus::Color(alpha, GetRValue(ref), GetGValue(ref), GetBValue(ref));
}

void CLiveChartCtrl::ComputeAxisBounds(double& yMin, double& yMax,
                                       std::int64_t& xMin, std::int64_t& xMax) const {
    bool hasData = false;
    yMin = std::numeric_limits<double>::max();
    yMax = std::numeric_limits<double>::lowest();
    xMin = std::numeric_limits<std::int64_t>::max();
    xMax = std::numeric_limits<std::int64_t>::lowest();

    for (std::size_t s = 0U; s < series_.size(); ++s) {
        const auto& pts = series_[s].samples;
        for (std::size_t i = 0U; i < pts.size(); ++i) {
            hasData = true;
            yMin = (std::min)(yMin, pts[i].value);
            yMax = (std::max)(yMax, pts[i].value);
            xMin = (std::min)(xMin, pts[i].timestampMs);
            xMax = (std::max)(xMax, pts[i].timestampMs);
        }
    }

    if (hasWarning_) {
        if (!hasData) {
            yMin = warningVal_ - 10.0;
            yMax = warningVal_ + 10.0;
        } else {
            yMin = (std::min)(yMin, warningVal_);
            yMax = (std::max)(yMax, warningVal_);
        }
    }
    if (hasCritical_) {
        if (!hasData && !hasWarning_) {
            yMin = criticalVal_ - 10.0;
            yMax = criticalVal_ + 10.0;
        } else {
            yMin = (std::min)(yMin, criticalVal_);
            yMax = (std::max)(yMax, criticalVal_);
        }
    }

    if (!hasData) {
        if (!hasWarning_ && !hasCritical_) {
            yMin = 0.0;
            yMax = 100.0;
        }
        xMin = 0;
        xMax = 1;
        return;
    }

    if (std::fabs(yMax - yMin) < 1e-6) {
        yMin -= 1.0;
        yMax += 1.0;
    }
    const double pad = (yMax - yMin) * 0.12;
    yMin -= pad;
    yMax += pad;

    const double center = 0.5 * (yMin + yMax) + yPanOffset_;
    const double halfSpan = 0.5 * (yMax - yMin) / yZoomFactor_;
    yMin = center - halfSpan;
    yMax = center + halfSpan;

    if (xMax <= xMin) {
        xMax = xMin + 1000;
    }
}

void CLiveChartCtrl::RenderToGraphics(Gdiplus::Graphics& g, int width, int height) const {
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

    // Background & panel border
    Gdiplus::SolidBrush bgBrush(ToGdipColor(ThemeColors::kBgPanel));
    g.FillRectangle(&bgBrush, 0, 0, width, height);
    Gdiplus::Pen framePen(ToGdipColor(ThemeColors::kBorder), 1.0f);
    g.DrawRectangle(&framePen, 0, 0, width - 1, height - 1);

    const float padLeft = 64.0f;
    const float padRight = 24.0f;
    const float padTop = 34.0f;
    const float padBottom = 34.0f;
    const float plotW = static_cast<float>(width) - padLeft - padRight;
    const float plotH = static_cast<float>(height) - padTop - padBottom;
    if (plotW < 40.0f || plotH < 40.0f) {
        return;
    }

    Gdiplus::SolidBrush plotBrush(ToGdipColor(ThemeColors::kBgInput));
    g.FillRectangle(&plotBrush, padLeft, padTop, plotW, plotH);

    // Fonts
    Gdiplus::FontFamily uiFamily(L"Segoe UI");
    Gdiplus::Font titleFont(&uiFamily, 9.5f, Gdiplus::FontStyleBold, Gdiplus::UnitPoint);
    Gdiplus::Font axisFont(&uiFamily, 8.0f, Gdiplus::FontStyleRegular, Gdiplus::UnitPoint);
    Gdiplus::SolidBrush primaryText(ToGdipColor(ThemeColors::kTextPrimary));
    Gdiplus::SolidBrush mutedText(ToGdipColor(ThemeColors::kTextMuted));

    // Title
    const std::wstring wideTitle = Utf8ToWide(title_.empty() ? "Live Telemetry" : title_);
    g.DrawString(wideTitle.c_str(), -1, &titleFont, Gdiplus::PointF(padLeft, 10.0f), &primaryText);

    double yMin = 0.0;
    double yMax = 100.0;
    std::int64_t xMin = 0;
    std::int64_t xMax = 1;
    ComputeAxisBounds(yMin, yMax, xMin, xMax);

    auto mapY = [padTop, plotH, yMin, yMax](double v) -> float {
        const double ratio = (v - yMin) / (yMax - yMin);
        return padTop + plotH - static_cast<float>(ratio * plotH);
    };
    auto mapX = [padLeft, plotW, xMin, xMax](std::int64_t ts) -> float {
        const double ratio = static_cast<double>(ts - xMin) / static_cast<double>(xMax - xMin);
        return padLeft + static_cast<float>(ratio * plotW);
    };

    // Horizontal gridlines & Y ticks
    Gdiplus::Pen gridPen(ToGdipColor(ThemeColors::kBorder, 130), 1.0f);
    const int yTicks = 5;
    Gdiplus::StringFormat rightFmt;
    rightFmt.SetAlignment(Gdiplus::StringAlignmentFar);
    rightFmt.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    for (int i = 0; i <= yTicks; ++i) {
        const double frac = static_cast<double>(i) / static_cast<double>(yTicks);
        const double val = yMin + frac * (yMax - yMin);
        const float py = mapY(val);
        g.DrawLine(&gridPen, padLeft, py, padLeft + plotW, py);

        std::ostringstream oss;
        oss << std::fixed << std::setprecision(1) << val;
        const std::wstring lbl = Utf8ToWide(oss.str());
        g.DrawString(lbl.c_str(), -1, &axisFont,
                     Gdiplus::RectF(4.0f, py - 9.0f, padLeft - 10.0f, 18.0f),
                     &rightFmt, &mutedText);
    }

    // Vertical gridlines & X timestamps
    bool hasAnyPts = false;
    for (std::size_t s = 0U; s < series_.size(); ++s) {
        if (!series_[s].samples.empty()) {
            hasAnyPts = true;
            break;
        }
    }
    const int xTicks = 5;
    Gdiplus::StringFormat centerFmt;
    centerFmt.SetAlignment(Gdiplus::StringAlignmentCenter);
    for (int i = 0; i <= xTicks; ++i) {
        const float px = padLeft + (plotW * static_cast<float>(i) / static_cast<float>(xTicks));
        g.DrawLine(&gridPen, px, padTop, px, padTop + plotH);
        if (hasAnyPts) {
            const std::int64_t ts = xMin + static_cast<std::int64_t>(
                (static_cast<double>(xMax - xMin) * i) / xTicks);
            std::string iso = idms::core::FormatUtcIso8601(ts);
            if (iso.size() >= 19U) {
                iso = iso.substr(11U, 8U);  // HH:MM:SS
            }
            const std::wstring wIso = Utf8ToWide(iso);
            g.DrawString(wIso.c_str(), -1, &axisFont,
                         Gdiplus::RectF(px - 36.0f, padTop + plotH + 6.0f, 72.0f, 18.0f),
                         &centerFmt, &mutedText);
        }
    }

    // Clip plot interior for thresholds & curves
    Gdiplus::Region clipRegion(Gdiplus::RectF(padLeft, padTop, plotW, plotH));
    g.SetClip(&clipRegion);

    // Warning / Critical dashed threshold lines
    auto drawThreshold = [&](double val, COLORREF color, const wchar_t* tag) {
        const float py = mapY(val);
        if (py < padTop - 2.0f || py > padTop + plotH + 2.0f) {
            return;
        }
        Gdiplus::Pen tPen(ToGdipColor(color, 210), 1.3f);
        tPen.SetDashStyle(Gdiplus::DashStyleDash);
        g.DrawLine(&tPen, padLeft, py, padLeft + plotW, py);
        Gdiplus::SolidBrush tBrush(ToGdipColor(color, 230));
        g.DrawString(tag, -1, &axisFont, Gdiplus::PointF(padLeft + 6.0f, py - 15.0f), &tBrush);
    };
    if (hasWarning_) {
        drawThreshold(warningVal_, ThemeColors::kStatusAmber, L"WARN");
    }
    if (hasCritical_) {
        drawThreshold(criticalVal_, ThemeColors::kStatusRed, L"CRIT");
    }

    // Curves
    if (!hasAnyPts) {
        Gdiplus::StringFormat emptyFmt;
        emptyFmt.SetAlignment(Gdiplus::StringAlignmentCenter);
        emptyFmt.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        g.DrawString(L"Waiting for telemetry samples...", -1, &axisFont,
                     Gdiplus::RectF(padLeft, padTop, plotW, plotH), &emptyFmt, &mutedText);
    } else {
        for (std::size_t s = 0U; s < series_.size(); ++s) {
            const auto& pts = series_[s].samples;
            if (pts.size() < 2U) {
                continue;
            }
            std::vector<Gdiplus::PointF> poly;
            poly.reserve(pts.size());
            for (std::size_t i = 0U; i < pts.size(); ++i) {
                poly.push_back(Gdiplus::PointF(mapX(pts[i].timestampMs), mapY(pts[i].value)));
            }
            Gdiplus::Pen linePen(ToGdipColor(series_[s].color, 245), 1.9f);
            linePen.SetLineJoin(Gdiplus::LineJoinRound);
            g.DrawLines(&linePen, &poly[0], static_cast<INT>(poly.size()));
        }
    }

    // Crosshair & tooltip readout
    if (hasAnyPts && hasHover_ &&
        hoverPt_.x >= static_cast<int>(padLeft) && hoverPt_.x <= static_cast<int>(padLeft + plotW) &&
        hoverPt_.y >= static_cast<int>(padTop) && hoverPt_.y <= static_cast<int>(padTop + plotH)) {
        Gdiplus::Pen crossPen(ToGdipColor(ThemeColors::kTextMuted, 170), 1.0f);
        crossPen.SetDashStyle(Gdiplus::DashStyleDot);
        g.DrawLine(&crossPen, static_cast<float>(hoverPt_.x), padTop,
                   static_cast<float>(hoverPt_.x), padTop + plotH);

        const double frac = (static_cast<double>(hoverPt_.x) - padLeft) / plotW;
        const std::int64_t hoverTs = xMin + static_cast<std::int64_t>(frac * (xMax - xMin));

        std::string tipTime = idms::core::FormatUtcIso8601(hoverTs);
        if (tipTime.size() >= 19U) {
            tipTime = tipTime.substr(11U, 8U);
        }
        std::ostringstream tip;
        tip << tipTime;
        for (std::size_t s = 0U; s < series_.size(); ++s) {
            const auto& pts = series_[s].samples;
            if (pts.empty()) {
                continue;
            }
            std::size_t bestIdx = 0U;
            std::int64_t bestDist = std::llabs(pts[0].timestampMs - hoverTs);
            for (std::size_t i = 1U; i < pts.size(); ++i) {
                const std::int64_t d = std::llabs(pts[i].timestampMs - hoverTs);
                if (d < bestDist) {
                    bestDist = d;
                    bestIdx = i;
                }
            }
            tip << "\n" << series_[s].label << ": "
                << std::fixed << std::setprecision(2) << pts[bestIdx].value
                << (series_[s].unit.empty() ? "" : (" " + series_[s].unit));
            const float px = mapX(pts[bestIdx].timestampMs);
            const float py = mapY(pts[bestIdx].value);
            Gdiplus::SolidBrush dotBrush(ToGdipColor(series_[s].color));
            g.FillEllipse(&dotBrush, px - 3.5f, py - 3.5f, 7.0f, 7.0f);
        }

        g.ResetClip();
        const float boxW = 185.0f;
        const float boxH = static_cast<float>(24 + series_.size() * 16);
        float boxX = static_cast<float>(hoverPt_.x) + 12.0f;
        if (boxX + boxW > padLeft + plotW) {
            boxX = static_cast<float>(hoverPt_.x) - boxW - 12.0f;
        }
        const float boxY = padTop + 8.0f;
        Gdiplus::SolidBrush tipBg(Gdiplus::Color(225, 24, 27, 34));
        g.FillRectangle(&tipBg, boxX, boxY, boxW, boxH);
        g.DrawRectangle(&framePen, boxX, boxY, boxW, boxH);
        const std::wstring wTip = Utf8ToWide(tip.str());
        g.DrawString(wTip.c_str(), -1, &axisFont,
                     Gdiplus::RectF(boxX + 8.0f, boxY + 5.0f, boxW - 14.0f, boxH - 8.0f),
                     nullptr, &primaryText);
    } else {
        g.ResetClip();
    }

    // Plot border
    g.DrawRectangle(&framePen, padLeft, padTop, plotW, plotH);

    // Legend (top-right)
    float legendX = padLeft + plotW;
    for (int s = static_cast<int>(series_.size()) - 1; s >= 0; --s) {
        const std::wstring lbl = Utf8ToWide(series_[s].label);
        Gdiplus::RectF measured;
        g.MeasureString(lbl.c_str(), -1, &axisFont, Gdiplus::PointF(0.0f, 0.0f), &measured);
        legendX -= (measured.Width + 22.0f);
        Gdiplus::SolidBrush swBrush(ToGdipColor(series_[s].color));
        g.FillRectangle(&swBrush, legendX, 13.0f, 10.0f, 10.0f);
        g.DrawString(lbl.c_str(), -1, &axisFont, Gdiplus::PointF(legendX + 14.0f, 10.0f), &mutedText);
        legendX -= 10.0f;
    }
}

void CLiveChartCtrl::OnPaint() {
    CPaintDC dc(this);
    CRect rc;
    GetClientRect(&rc);
    if (rc.Width() <= 0 || rc.Height() <= 0) {
        return;
    }

    // Double-buffered GDI+ offscreen bitmap eliminates all flicker.
    Gdiplus::Bitmap buffer(rc.Width(), rc.Height(), PixelFormat32bppPARGB);
    Gdiplus::Graphics memG(&buffer);
    RenderToGraphics(memG, rc.Width(), rc.Height());

    Gdiplus::Graphics screenG(dc.GetSafeHdc());
    screenG.DrawImage(&buffer, 0, 0);
}

BOOL CLiveChartCtrl::OnEraseBkgnd(CDC* /*pDC*/) {
    return TRUE;
}

void CLiveChartCtrl::OnMouseMove(UINT /*nFlags*/, CPoint point) {
    if (!trackingMouse_) {
        TRACKMOUSEEVENT tme;
        tme.cbSize = sizeof(tme);
        tme.dwFlags = TME_LEAVE;
        tme.hwndTrack = GetSafeHwnd();
        tme.dwHoverTime = 0;
        ::TrackMouseEvent(&tme);
        trackingMouse_ = true;
    }
    if (dragging_) {
        CRect rc;
        GetClientRect(&rc);
        double yMin = 0.0;
        double yMax = 100.0;
        std::int64_t xMin = 0;
        std::int64_t xMax = 1;
        ComputeAxisBounds(yMin, yMax, xMin, xMax);
        const int dy = point.y - dragLastPt_.y;
        const double plotH = static_cast<double>((std::max)(40, rc.Height() - 68));
        yPanOffset_ += (static_cast<double>(dy) / plotH) * (yMax - yMin);
        dragLastPt_ = point;
    }
    hasHover_ = true;
    hoverPt_ = point;
    Invalidate(FALSE);
}

void CLiveChartCtrl::OnMouseLeave() {
    trackingMouse_ = false;
    hasHover_ = false;
    dragging_ = false;
    Invalidate(FALSE);
}

void CLiveChartCtrl::OnLButtonDown(UINT /*nFlags*/, CPoint point) {
    dragging_ = true;
    dragLastPt_ = point;
    SetCapture();
}

void CLiveChartCtrl::OnLButtonUp(UINT /*nFlags*/, CPoint /*point*/) {
    if (dragging_) {
        dragging_ = false;
        ::ReleaseCapture();
    }
}

void CLiveChartCtrl::OnLButtonDblClk(UINT /*nFlags*/, CPoint /*point*/) {
    ResetZoom();
}

BOOL CLiveChartCtrl::OnMouseWheel(UINT /*nFlags*/, short zDelta, CPoint /*pt*/) {
    if (zDelta > 0) {
        yZoomFactor_ = (std::min)(10.0, yZoomFactor_ * 1.18);
    } else if (zDelta < 0) {
        yZoomFactor_ = (std::max)(0.25, yZoomFactor_ / 1.18);
    }
    Invalidate(FALSE);
    return TRUE;
}

}  // namespace ui
}  // namespace idms
