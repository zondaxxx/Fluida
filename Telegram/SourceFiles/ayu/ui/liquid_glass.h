#pragma once

#include <QtGui/QColor>

namespace style {
struct ComposeControls;
} // namespace style

namespace HistoryView {
class Element;
} // namespace HistoryView

namespace Window {
class SessionController;
} // namespace Window

namespace Ayu {

inline constexpr auto kGlassActive = "liquidGlassActive";

struct GlassStyle {
	int transparency = 0;
	int blur = 0;
	int roundness = 0;
	int spacing = 0;
	int highlights = 0;
};

[[nodiscard]] GlassStyle CurrentGlassStyle();
[[nodiscard]] bool SupportsWindowGlass();
[[nodiscard]] bool LiquidGlassActive(not_null<const QWidget*> widget);
[[nodiscard]] bool ChatGlassEnabled();
[[nodiscard]] const style::ComposeControls &ChatComposeStyle();
[[nodiscard]] QColor GlassTint(QColor color, int minAlpha);
[[nodiscard]] int GlassRadius(int maximum);

void ApplyGlassTransparency(
	QPainter &p,
	QRect rect,
	not_null<const QWidget*> widget);
void PaintGlassSelection(QPainter &p, QRect rect, QColor color);
void PaintGlassBar(
	QPainter &p,
	not_null<Window::SessionController*> controller,
	QRect rect,
	QPoint origin,
	QColor color,
	const Fn<std::pair<HistoryView::Element*, QPoint>(int)> &lookup = nullptr,
	const GlassStyle *preview = nullptr);

} // namespace Ayu
