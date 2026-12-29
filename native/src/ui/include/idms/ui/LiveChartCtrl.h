#ifndef IDMS_UI_LIVE_CHART_CTRL_H_
#define IDMS_UI_LIVE_CHART_CTRL_H_

#include <afxwin.h>
#include <objidl.h>
#include <gdiplus.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "idms/domain/Entities.h"

namespace idms {
namespace ui {

struct ChartSeries {
    std::string label;
    std::string unit;
    COLORREF color;
    std::vector<idms::domain::TelemetrySample> samples;

    ChartSeries() : color(RGB(56, 189, 248)) {}
};

// ---------------------------------------------------------------------------
// Custom double-buffered GDI+ real-time strip-chart control.
// Features:
//   - Multi-series anti-aliased curves rendered offscreen (zero flicker)
//   - Dashed Warning / Critical horizontal threshold lines
//   - Mouse-wheel zoom, click-drag pan, double-click zoom reset
//   - Live crosshair readout showing nearest timestamp & per-series values
// ---------------------------------------------------------------------------
class CLiveChartCtrl : public CWnd {
public:
    CLiveChartCtrl();
    ~CLiveChartCtrl() override = default;

    BOOL CreateChart(CWnd* parent, const CRect& rect, UINT nID);

    void SetTitle(const std::string& title);
    void SetSeries(const std::vector<ChartSeries>& series);
    void SetThresholds(bool hasWarning, double warningVal, bool hasCritical, double criticalVal);
    void ResetZoom();

protected:
    afx_msg void OnPaint();
    afx_msg BOOL OnEraseBkgnd(CDC* pDC);
    afx_msg void OnMouseMove(UINT nFlags, CPoint point);
    afx_msg void OnMouseLeave();
    afx_msg void OnLButtonDown(UINT nFlags, CPoint point);
    afx_msg void OnLButtonUp(UINT nFlags, CPoint point);
    afx_msg void OnLButtonDblClk(UINT nFlags, CPoint point);
    afx_msg BOOL OnMouseWheel(UINT nFlags, short zDelta, CPoint pt);

    DECLARE_MESSAGE_MAP()

private:
    static Gdiplus::Color ToGdipColor(COLORREF ref, BYTE alpha = 255);
    void ComputeAxisBounds(double& yMin, double& yMax, std::int64_t& xMin, std::int64_t& xMax) const;
    void RenderToGraphics(Gdiplus::Graphics& g, int width, int height) const;

    std::string title_;
    std::vector<ChartSeries> series_;
    bool hasWarning_;
    double warningVal_;
    bool hasCritical_;
    double criticalVal_;

    // Interactive viewport state
    double yZoomFactor_;
    double yPanOffset_;
    bool dragging_;
    CPoint dragLastPt_;
    bool trackingMouse_;
    bool hasHover_;
    CPoint hoverPt_;
};

}  // namespace ui
}  // namespace idms

#endif  // IDMS_UI_LIVE_CHART_CTRL_H_
