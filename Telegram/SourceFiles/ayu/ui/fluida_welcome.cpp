#include "ayu/ui/fluida_welcome.h"

#include "data/data_user.h"
#include "info/info_memento.h"
#include "info/stories/info_stories_widget.h"
#include "main/main_session.h"
#include "mainwidget.h"
#include "ui/effects/animations.h"
#include "ui/painter.h"
#include "ui/power_saving.h"
#include "ui/rp_widget.h"
#include "ui/ui_utility.h"
#include "window/window_session_controller.h"

#include "styles/style_fluida_profile.h"
#include "styles/style_intro.h"

#include <QtGui/QPainterPath>

namespace Ayu::Fluida {
namespace {

namespace Ui = ::Ui;

constexpr auto kWelcomeDuration = crl::time(650);

[[nodiscard]] float64 Smooth(float64 time, float64 start, float64 end) {
	const auto t = std::clamp((time - start) / (end - start), 0., 1.);
	return t * t * (3. - 2. * t);
}

[[nodiscard]] QRectF Blend(QRectF a, QRectF b, float64 t) {
	return QRectF(
		a.topLeft() + (b.topLeft() - a.topLeft()) * t,
		a.size() + (b.size() - a.size()) * t);
}

void PaintWave(QPainter &p, QRectF frame, float64 time, float64 fold) {
	constexpr auto kColumns = 200;
	constexpr auto kRows = 18;
	const auto pitch = std::max(
		float64(st::introMonoOrbitPitch),
		frame.width() / kColumns);
	const auto count = std::min(kColumns, int(std::ceil(frame.width() / pitch)));
	const auto opacity = Smooth(time, 0., .14) * (1. - Smooth(time, .42, .84));
	auto points = std::array<QPointF, kColumns + 1>();
	auto pen = QPen(anim::color(st::windowBgActive, st::windowFg, fold * .6));
	pen.setCapStyle(Qt::RoundCap);
	for (auto j = -kRows; j <= kRows; ++j) {
		const auto v = j / float64(kRows);
		const auto weight = 1. - v * v;
		pen.setWidthF(pitch * (.15 + .46 * weight));
		p.setPen(pen);
		p.setOpacity(opacity * weight * .88);
		for (auto i = 0; i <= count; ++i) {
			const auto x = (i + .5 * (j & 1)) * pitch;
			const auto u = x / frame.width() - .5;
			const auto phase = 6.7 * u + 5.2 * time + .38 * v;
			const auto y = .5
				+ .23 * std::sin(phase)
				+ .09 * std::sin(phase * 1.45 - 4. * time)
				+ .24 * v;
			points[i] = frame.topLeft() + QPointF(x, y * frame.height());
		}
		p.drawPoints(points.data(), count + 1);
	}
}

void PaintWelcome(
		QPainter &p,
		QRect bounds,
		QPoint origin,
		QRect target,
		const QPixmap &login,
		const QPixmap &cover,
		float64 time) {
	const auto open = Smooth(time, 0., .43);
	const auto fold = Smooth(time, .42, .85);
	const auto side = st::introQrCenterSize;
	auto seed = QRectF(0., 0., side, side);
	seed.moveCenter(origin);
	const auto skip = st::introMonoScanSkip;
	const auto full = bounds.adjusted(skip, skip, -skip, -skip);
	const auto frame = Blend(Blend(seed, full, open), target, fold);
	const auto radius = (1. - fold) * (side * .5 + side * open)
		+ fold * st::fluidaHomeRadius;
	auto mask = QPainterPath();
	mask.addRoundedRect(frame, radius, radius);
	p.setOpacity(1. - Smooth(time, .45, .78));
	p.fillRect(bounds, st::windowBg->b);
	if (time < .32) {
		p.setOpacity(1. - Smooth(time, .05, .32));
		p.drawPixmap(QPoint(), login);
	}
	p.setClipPath(mask);
	p.setOpacity(Smooth(time, 0., .08) * (1. - Smooth(time, .72, 1.)));
	const auto bg = anim::color(
		st::windowBgActive,
		st::windowBgOver,
		Smooth(time, 0., .24));
	p.fillRect(frame, bg);
	if (fold > 0.) {
		auto source = QRectF(
			QPointF(),
			frame.size().scaled(cover.size(), Qt::KeepAspectRatio));
		source.moveCenter(QRectF(cover.rect()).center());
		p.setOpacity(Smooth(time, .42, .73) * (1. - Smooth(time, .84, 1.)));
		p.drawPixmap(frame, cover, source);
	}
	if (time < .84) {
		PaintWave(p, frame, time, fold);
	}
}

} // namespace

void ShowWelcome(not_null<MainWidget*> main, QPoint origin, QPixmap login) {
	const auto controller = main->controller();
	const auto animate = !login.isNull()
		&& !anim::Disabled()
		&& !PowerSaving::On(PowerSaving::kAnimations);
	main->setProperty("fluidaLoginReveal", animate);
	controller->showSection(
		Info::Stories::MakeMyProfile(controller->session().user()),
		anim::type::instant);
	main->setProperty("fluidaLoginReveal", false);
	if (!animate) {
		return;
	}
	const auto cover = main->findChild<QWidget*>(u"fluidaProfileCover"_q);
	if (!cover || cover->size().isEmpty()) {
		return;
	}
	const auto body = main->parentWidget();
	const auto target = QRect(cover->mapTo(body, QPoint()), cover->size());
	const auto layer = Ui::CreateChild<Ui::RpWidget>(body);
	layer->setAttribute(Qt::WA_TransparentForMouseEvents);
	layer->setGeometry(body->rect());
	const auto motion = layer->lifetime().make_state<Ui::Animations::Simple>();
	layer->paintRequest() | rpl::on_next([=, image = Ui::GrabWidget(cover)] {
		auto p = Painter(layer);
		auto hq = PainterHighQualityEnabler(p);
		PaintWelcome(
			p,
			layer->rect(),
			origin,
			target,
			login,
			image,
			motion->value(1.));
	}, layer->lifetime());
	QObject::connect(cover, &QObject::destroyed, layer, &QObject::deleteLater);
	motion->start([=] { layer->update(); }, 0., 1., kWelcomeDuration);
	motion->setFinishedCallback([=] { layer->deleteLater(); });
	layer->show();
}

} // namespace Ayu::Fluida
