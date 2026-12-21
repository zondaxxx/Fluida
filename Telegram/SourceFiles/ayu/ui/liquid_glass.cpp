#include "ayu/ui/liquid_glass.h"

#include "ayu/ayu_settings.h"
#include "ayu/ui/fluida.h"
#include "base/platform/base_platform_info.h"
#include "history/view/history_view_element.h"
#include "mainwidget.h"
#include "ui/chat/chat_style.h"
#include "ui/chat/chat_theme.h"
#include "ui/image/image_prepare.h"
#include "ui/painter.h"
#include "window/section_widget.h"
#include "window/window_session_controller.h"

#include "styles/style_ayu_styles.h"
#include "styles/style_chat_helpers.h"

#include <QtCore/QOperatingSystemVersion>
#include <QtGui/QPainterPath>
#include <QtGui/QPixmapCache>
#include <QtWidgets/QWidget>

namespace Ayu {
namespace {

[[nodiscard]] QRect GlassBounds(QRect rect, QMargins inset, int spacing) {
	return rect.marginsRemoved(inset * (spacing / 50.));
}

[[nodiscard]] QColor Tint(QColor color, int minAlpha, int transparency) {
	const auto opacity = 255 - ((255 - minAlpha) * transparency / 100);
	color.setAlpha(std::min(color.alpha(), opacity));
	return color;
}

void PaintGlassHighlight(QPainter &p, QRect rect, int radius, int intensity) {
	if (!intensity) {
		return;
	}
	p.setOpacity(p.opacity() * intensity / 100.);
	const auto line = st::lineWidth;
	const auto inset = line / 2.;
	const auto bounds = QRectF(rect).adjusted(inset, inset, -inset, -inset);
	if (Fluida::Enabled()) {
		p.setBrush(Qt::NoBrush);
		p.setPen(QPen(QColor(255, 255, 255, 58), line));
		p.drawRoundedRect(bounds, radius, radius);
		return;
	}
	auto shine = QLinearGradient(bounds.topLeft(), bounds.bottomLeft());
	shine.setColorAt(0., QColor(255, 255, 255, 52));
	shine.setColorAt(.12, QColor(255, 255, 255, 18));
	shine.setColorAt(.53, Qt::transparent);
	shine.setColorAt(.94, QColor(0, 0, 0, 14));
	shine.setColorAt(1., QColor(255, 255, 255, 18));
	auto edge = QLinearGradient(bounds.topLeft(), bounds.bottomRight());
	edge.setColorAt(0., QColor(255, 255, 255, 182));
	edge.setColorAt(.24, QColor(255, 255, 255, 44));
	edge.setColorAt(.65, QColor(255, 255, 255, 22));
	edge.setColorAt(1., QColor(255, 255, 255, 138));
	p.setBrush(shine);
	p.setPen(QPen(QBrush(edge), line));
	p.drawRoundedRect(bounds, radius, radius);
}

void PaintBubbles(
		QPainter &p,
		not_null<Window::SessionController*> controller,
		QRect rect,
		const Fn<std::pair<HistoryView::Element*, QPoint>(int)> &lookup) {
	// Painting the message list itself can mark unseen messages as read.
	for (auto y = rect.top(); y <= rect.bottom();) {
		const auto [view, origin] = lookup(y);
		if (!view
			|| origin.y() + view->height() <= y
			|| origin.y() > rect.bottom()) {
			break;
		}
		y = origin.y() + view->height();
		if (!view->hasBubble()) {
			continue;
		}
		const auto &style = controller->chatStyle()->messageStyle(
			view->hasOutLayout(),
			false);
		const auto radius = st::glassSelectionRadius;
		p.setPen(Qt::NoPen);
		p.setBrush(style.msgBg);
		p.drawRoundedRect(
			view->innerGeometry().translated(origin),
			radius,
			radius);
	}
}

[[nodiscard]] QImage RefractEdges(
		const QImage &source,
		int edge,
		int radius) {
	auto result = QImage(source.size(), source.format());
	const auto w = source.width();
	const auto h = source.height();
	edge = std::min({ edge, w / 2, h / 2 });
	radius = std::min({ radius, w / 2, h / 2 });
	if (!edge) {
		return source;
	}
	const auto bend = [=](int distance) {
		const auto t = 1. - distance / double(edge);
		return distance + qRound(edge * .65 * t * t);
	};
	for (auto y = 0; y != h; ++y) {
		const auto row = (y < edge)
			? bend(y)
			: (y >= h - edge)
			? h - 1 - bend(h - 1 - y)
			: y;
		const auto from = reinterpret_cast<const QRgb*>(source.constScanLine(row));
		const auto to = reinterpret_cast<QRgb*>(result.scanLine(y));
		std::copy_n(from + edge, w - 2 * edge, to + edge);
		for (auto x = 0; x != edge; ++x) {
			const auto sample = bend(x);
			to[x] = from[sample];
			to[w - 1 - x] = from[w - 1 - sample];
		}
	}
	for (auto y = 0; y < radius; ++y) {
		const auto dy = radius - y - .5;
		for (auto x = 0; x < radius; ++x) {
			const auto dx = radius - x - .5;
			const auto length = std::sqrt(dx * dx + dy * dy);
			const auto distance = std::max(radius - length, 0.);
			if (distance >= edge) {
				break;
			}
			const auto t = 1. - distance / edge;
			const auto shift = edge * .65 * t * t / length;
			const auto sx = x + qRound(dx * shift);
			const auto sy = y + qRound(dy * shift);
			for (const auto flip : { false, true }) {
				const auto from = reinterpret_cast<const QRgb*>(
					source.constScanLine(flip ? h - 1 - sy : sy));
				const auto to = reinterpret_cast<QRgb*>(
					result.scanLine(flip ? h - 1 - y : y));
				to[x] = from[sx];
				to[w - 1 - x] = from[w - 1 - sx];
			}
		}
	}
	return result;
}

[[nodiscard]] QPixmap BarBackdrop(
		not_null<Window::SessionController*> controller,
		QRect rect,
		QPoint origin,
		QSize fill,
		int blurPercent,
		int radius,
		const Fn<std::pair<HistoryView::Element*, QPoint>(int)> &lookup) {
	const auto content = controller->content();
	const auto offset = origin - QPoint(0, content->backgroundFromY());
	const auto blur = st::glassBlurMax * blurPercent / 100;
	const auto theme = controller->currentChatTheme();
	const auto &state = theme->backgroundState({});
	auto key = QString();
	if (!lookup && !theme->background().giftId && state.shown == 1.
		&& !state.now.pixmap.isNull() && state.now.area == fill) {
		key = u"fluida-bar-%1-%2-%3-%4-%5-%6-%7-%8"_q
			.arg(state.now.pixmap.cacheKey())
			.arg(rect.x() + offset.x())
			.arg(rect.y() + offset.y())
			.arg(rect.width())
			.arg(rect.height())
			.arg(blur)
			.arg(radius)
			.arg(Fluida::Enabled() ? Fluida::Dimming() : 0);
		auto cached = QPixmap();
		if (QPixmapCache::find(key, &cached)) {
			return cached;
		}
	}
	const auto scale = std::clamp(blur / 3, 1, 4);
	const auto size = (rect.size() / scale).expandedTo(QSize(1, 1));
	auto image = QImage(size, QImage::Format_RGB32);
	image.fill(st::windowBg->c.rgb());
	{
		auto q = QPainter(&image);
		q.scale(
			size.width() / double(rect.width()),
			size.height() / double(rect.height()));
		q.translate(-rect.topLeft() - offset);
		Window::SectionWidget::PaintBackground(
			q,
			controller->currentChatTheme(),
			fill,
			rect.translated(offset),
			true);
		if (lookup && blur) {
			q.translate(offset);
			PaintBubbles(q, controller, rect, lookup);
		}
	}
	auto result = QPixmap::fromImage(RefractEdges(
		Images::BlurLargeImage(std::move(image), blur / scale),
		st::glassEdgeWidth / scale,
		radius / scale));
	if (!key.isEmpty()) {
		QPixmapCache::insert(key, result);
	}
	return result;
}

} // namespace

GlassStyle CurrentGlassStyle() {
	const auto &settings = AyuSettings::getInstance();
	return {
		.transparency = settings.glassTransparency(),
		.blur = settings.glassBlur(),
		.roundness = settings.glassRoundness(),
		.spacing = settings.glassSpacing(),
		.highlights = settings.glassHighlights(),
	};
}

bool SupportsWindowGlass() {
	return Platform::IsMac()
		|| (Platform::IsWindows()
			&& QOperatingSystemVersion::current().microVersion() >= 22621);
}

bool LiquidGlassActive(not_null<const QWidget*> widget) {
	return ChatGlassEnabled()
		&& widget->window()->property(kGlassActive).toBool();
}

bool ChatGlassEnabled() {
	return (Platform::IsMac() || Platform::IsWindows())
		&& AyuSettings::getInstance().liquidGlass();
}

const style::ComposeControls &ChatComposeStyle() {
	return (Platform::IsMac() || Platform::IsWindows())
		? st::glassComposeControls
		: st::defaultComposeControls;
}

QColor GlassTint(QColor color, int minAlpha) {
	return Tint(color, minAlpha, AyuSettings::getInstance().glassTransparency());
}

int GlassRadius(int maximum) {
	return qRound(maximum * AyuSettings::getInstance().glassRoundness() / 100.);
}

void ApplyGlassTransparency(
		QPainter &p,
		QRect rect,
		not_null<const QWidget*> widget) {
	if (!LiquidGlassActive(widget)) {
		return;
	}
	p.save();
	p.setCompositionMode(QPainter::CompositionMode_DestinationIn);
	p.fillRect(rect, GlassTint(Qt::black, 0));
	p.restore();
}

void PaintGlassSelection(QPainter &p, QRect rect, QColor color) {
	const auto &settings = AyuSettings::getInstance();
	rect = GlassBounds(rect, st::glassSelectionInset, settings.glassSpacing());
	if (rect.isEmpty()) {
		return;
	}
	const auto radius = GlassRadius(std::min(rect.width(), rect.height()) / 2);
	p.save();
	p.setRenderHint(QPainter::Antialiasing);
	p.setBrush(color);
	p.setPen(Qt::NoPen);
	p.drawRoundedRect(rect, radius, radius);
	PaintGlassHighlight(p, rect, radius, settings.glassHighlights());
	p.restore();
}

void PaintGlassBar(
		QPainter &p,
		not_null<Window::SessionController*> controller,
		QRect rect,
		QPoint origin,
		QColor color,
		const Fn<std::pair<HistoryView::Element*, QPoint>(int)> &lookup,
		const GlassStyle *preview) {
	const auto style = preview ? *preview : CurrentGlassStyle();
	auto fill = QSize(rect.width(), controller->content()->height());
	const auto theme = controller->currentChatTheme();
	const auto area = theme->backgroundState({}).now.area;
	if (!area.isEmpty() && (preview || rect.x() > 0)) {
		fill = area;
	}
	if (preview) {
		origin = QPoint(0, controller->content()->backgroundFromY());
		Window::SectionWidget::PaintBackground(p, theme, fill, rect, true);
	}
	rect = GlassBounds(rect, st::glassComposeInset, style.spacing);
	if (rect.isEmpty()) {
		return;
	}
	const auto maxRadius = std::min({
		rect.width() / 2,
		rect.height() / 2,
		st::glassComposeRadius,
	});
	const auto radius = qRound(maxRadius * style.roundness / 100.);
	const auto tint = Tint(color, 78, style.transparency);
	p.save();
	p.setRenderHint(QPainter::Antialiasing);
	p.setRenderHint(QPainter::SmoothPixmapTransform);
	if (radius) {
		auto path = QPainterPath();
		path.addRoundedRect(rect, radius, radius);
		p.strokePath(path, QPen(QColor(0, 0, 0, 32), 2 * st::lineWidth));
		p.setClipPath(path, Qt::IntersectClip);
	}
	if (tint.alpha() < 255) {
		const auto native = LiquidGlassActive(controller->content());
		const auto opacity = native ? 1. - style.transparency / 100. : 1.;
		p.save();
		if (native) {
			p.setCompositionMode(QPainter::CompositionMode_Source);
			p.fillRect(rect, preview ? st::windowBg->c : QColor(Qt::transparent));
			p.setCompositionMode(QPainter::CompositionMode_SourceOver);
			p.setOpacity(p.opacity() * opacity);
		}
		if (opacity > 0.) {
			p.drawPixmap(rect, BarBackdrop(
				controller,
				rect,
				origin,
				fill,
				style.blur,
				radius,
				lookup));
		}
		p.restore();
	}
	p.fillRect(rect, tint);
	PaintGlassHighlight(p, rect, radius, style.highlights);
	p.restore();
}

} // namespace Ayu
