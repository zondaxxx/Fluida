#include "ayu/ui/fluida_page.h"

#include "ayu/ayu_settings.h"
#include "ayu/ui/fluida.h"
#include "ayu/ui/fluida_profile.h"
#include "ayu/ui/settings/settings_appearance.h"
#include "core/application.h"
#include "data/data_user.h"
#include "info/info_controller.h"
#include "info/info_memento.h"
#include "info/info_wrap_widget.h"
#include "info/settings/info_settings_widget.h"
#include "info/stories/info_stories_widget.h"
#include "main/main_session.h"
#include "settings/sections/settings_main.h"
#include "ui/effects/animations.h"
#include "ui/painter.h"
#include "ui/power_saving.h"
#include "ui/widgets/buttons.h"
#include "window/window_columns.h"
#include "window/window_controller.h"
#include "window/window_session_controller.h"
#include "styles/style_window.h"

#include <QtGui/QPainterPath>

namespace Ayu::Fluida {
namespace {

namespace Ui = ::Ui;
namespace Settings = ::Settings;

using Show = Window::SectionShow;
using Memento = Window::SectionMemento;

constexpr auto kHighlightDuration = crl::time(160);
constexpr auto kAppearanceDuration = crl::time(440);

void PaintReveal(
		QPainter &p,
		QRect bounds,
		QPoint origin,
		const QPixmap &before,
		float64 progress) {
	const auto furthest = std::hypot(
		std::max(origin.x(), bounds.width() - origin.x()),
		std::max(origin.y(), bounds.height() - origin.y()));
	const auto t = anim::sineInOut(1., progress);
	const auto radius = (furthest + st::lineWidth) * t;
	const auto pulse = std::sin(M_PI * t);
	auto edge = QPainterPath();
	constexpr auto kSamples = 144;
	for (auto i = 0; i != kSamples; ++i) {
		const auto a = 2. * M_PI * i / kSamples;
		const auto ripple = .029 * std::sin(3. * a + 5. * t)
			+ .013 * std::cos(5. * a - 7. * t);
		const auto r = radius * (1. + pulse * ripple);
		const auto dot = QPointF(origin) + r * QPointF(std::cos(a), std::sin(a));
		if (i) {
			edge.lineTo(dot);
		} else {
			edge.moveTo(dot);
		}
	}
	edge.closeSubpath();
	auto mask = QPainterPath();
	mask.addRect(bounds);
	mask.addPath(edge);
	const auto hq = PainterHighQualityEnabler(p);
	p.save();
	p.setClipPath(mask);
	p.drawPixmap(QPoint(), before);
	p.restore();
	auto pen = QPen(st::windowBgActive->c, st::lineWidth * 1.8);
	pen.setCapStyle(Qt::RoundCap);
	pen.setDashPattern({ .1, 3.2 });
	p.setOpacity(.82 * pulse);
	p.strokePath(edge, pen);
}

class PageSection final : public Window::SectionWidget {
public:
	PageSection(
		not_null<QWidget*> parent,
		not_null<Window::SessionController*> controller,
		not_null<Info::Memento*> info,
		const QRect &geometry);

	[[nodiscard]] Page page() const {
		return _profile ? Page::Profile : Page::Settings;
	}
	[[nodiscard]] Info::WrapWidget *details() const {
		return _details;
	}

	bool showInternal(not_null<Memento*> memento, const Show &params) override;
	bool showBackInternal() override;
	std::shared_ptr<Memento> createMemento() override;
	QRect floatPlayerAvailableRect() override;
	bool floatPlayerHandleWheelEvent(QEvent *e) override;

private:
	void showFinishedHook() override;
	void doSetInnerFocus() override;
	void paintEvent(QPaintEvent *e) override;
	void layoutPages();

	object_ptr<ProfileView> _profile = { nullptr };
	Info::WrapWidget *_menu = nullptr;
	Info::WrapWidget *_details = nullptr;

};

PageSection::PageSection(
		not_null<QWidget*> parent,
		not_null<Window::SessionController*> controller,
		not_null<Info::Memento*> info,
		const QRect &geometry)
: Window::SectionWidget(parent, controller) {
	setGeometry(geometry);
	if (PageFor(info.get()) == Page::Profile) {
		_profile = CreateProfile(this, controller, [=] {
			controller->showBackFromStack();
		});
	} else {
		const auto tag = Info::Settings::Tag{ session().user() };
		const auto split = geometry.width() >= st::fluidaSettingsSplit;
		const auto create = [&](not_null<Info::Memento*> state) {
			return Ui::CreateChild<Info::WrapWidget>(
				this,
				controller,
				split ? Info::Wrap::SettingsDetails : Info::Wrap::Narrow,
				state);
		};
		if (split && info->stackSize() == 1
			&& info->content()->section().settingsType() == Settings::MainId()) {
			auto style = Info::Memento(tag, Info::Section(Settings::AyuAppearanceId()));
			_details = create(&style);
		} else {
			_details = create(info);
		}
		_details->contentChanged() | rpl::on_next([=] {
			layoutPages();
		}, lifetime());
	}
	sizeValue() | rpl::on_next([=](QSize size) {
		if (_details && size.width() >= st::fluidaSettingsSplit) {
			const auto current = _details->controller()->section();
			if (current.type() == Info::Section::Type::Settings
				&& current.settingsType() == Settings::MainId()) {
				auto style = Info::Memento(
					Info::Settings::Tag{ session().user() },
					Info::Section(Settings::AyuAppearanceId()));
				_details->showInternal(&style, { Show::Way::ClearStack, anim::type::instant });
			}
		}
		layoutPages();
	}, lifetime());
}

void PageSection::layoutPages() {
	if (_profile) {
		_profile->setGeometry(rect());
		return;
	}
	const auto current = _details->controller()->section();
	const auto showMenu = width() >= st::fluidaSettingsSplit
		&& (current.type() != Info::Section::Type::Settings
			|| current.settingsType() != Settings::MainId());
	const auto split = showMenu
		? std::clamp(width() / 3, st::fluidaSettingsMenuMin, st::fluidaSettingsMenu)
		: 0;
	_details->setWrap(showMenu ? Info::Wrap::SettingsDetails : Info::Wrap::Narrow);
	if (showMenu) {
		if (!_menu) {
			auto list = Info::Memento(
				Info::Settings::Tag{ session().user() },
				Info::Section(Settings::MainId()));
			_menu = Ui::CreateChild<Info::WrapWidget>(
				this, controller(), Info::Wrap::SettingsMenu, &list);
		}
		_menu->updateGeometry({ 0, 0, split, height() }, false, true, 0, height());
	}
	if (_menu) {
		_menu->setVisible(showMenu && !animatingShow());
	}
	const auto left = split ? split + st::lineWidth : 0;
	_details->updateGeometry(
		{ left, 0, width() - left, height() }, false, true, 0, height());
}

void PageSection::showFinishedHook() {
	if (_profile) {
		_profile->reveal(parentWidget()->property("fluidaLoginReveal").toBool());
	} else if (_details) {
		layoutPages();
		if (_menu && !_menu->isHidden()) {
			_menu->showFast();
		}
		_details->showFast();
	}
}

void PageSection::doSetInnerFocus() {
	if (_details) {
		_details->setInnerFocus();
	} else {
		setFocus();
	}
}

void PageSection::paintEvent(QPaintEvent *e) {
	if (animatingShow()) {
		Window::SectionWidget::paintEvent(e);
	} else {
		QPainter(this).fillRect(e->rect(), st::windowBgOver->c);
	}
}

bool PageSection::showInternal(not_null<Memento*> memento, const Show &params) {
	if (PageFor(memento) != page()) {
		return false;
	}
	if (_profile) {
		return true;
	}
	const auto info = static_cast<Info::Memento*>(memento.get());
	if (info->stackSize() == 1
		&& info->content()->section().settingsType() == Settings::MainId()) {
		if (_menu && !_menu->isHidden()) {
			_menu->setInnerFocus();
			return true;
		}
		const auto current = _details->controller()->section();
		if (current.type() == Info::Section::Type::Settings
			&& current.settingsType() == Settings::MainId()) {
			_details->setInnerFocus();
			return true;
		}
		return _details->showInternal(memento, params.withWay(Show::Way::ClearStack));
	}
	return _details->showInternal(memento, params);
}

bool PageSection::showBackInternal() {
	return _details && _details->closeByBackButton();
}

std::shared_ptr<Memento> PageSection::createMemento() {
	if (_profile) {
		return Info::Stories::MakeMyProfile(session().user());
	}
	return _details->createMemento();
}

QRect PageSection::floatPlayerAvailableRect() {
	return _details ? _details->floatPlayerAvailableRect() : mapToGlobal(rect());
}

bool PageSection::floatPlayerHandleWheelEvent(QEvent *e) {
	return _details && _details->floatPlayerHandleWheelEvent(e);
}

} // namespace

bool ApplyWithReveal(
		not_null<Window::Controller*> window,
		not_null<QWidget*> trigger,
		Fn<bool()> apply) {
	const auto body = window->widget()->bodyWidget();
	if (!body->isAncestorOf(trigger)
		|| !trigger->isVisible()
		|| window->locked()
		|| !window->sessionController()
		|| AyuSettings::getInstance().streamerMode()
		|| anim::Disabled()
		|| PowerSaving::On(PowerSaving::kAnimations)) {
		return apply();
	}
	const auto origin = trigger->mapTo(body, trigger->rect().center());
	const auto bounds = body->rect();
	if (!bounds.contains(origin)) {
		return apply();
	}
	const auto guard = base::make_weak(window.get());
	const auto session = window->sessionController();
	const auto name = u"fluidaAppearanceReveal"_q;
	const auto before = window->widget()->grabForSlideAnimation();
	if (!apply()) {
		return false;
	}
	if (!guard || window->locked() || window->sessionController() != session
		|| before.isNull() || body->rect() != bounds) {
		return true;
	}
	if (const auto previous = body->findChild<QWidget*>(name, Qt::FindDirectChildrenOnly)) {
		previous->hide();
		previous->deleteLater();
	}
	const auto layer = Ui::CreateChild<Ui::RpWidget>(body);
	layer->setObjectName(name);
	layer->setGeometry(bounds);
	layer->setAttribute(Qt::WA_TransparentForMouseEvents);
	const auto motion = layer->lifetime().make_state<Ui::Animations::Simple>();
	layer->paintOn([=](QPainter &p) {
		if (body->rect() == bounds && !window->locked()
			&& window->sessionController() == session
			&& !AyuSettings::getInstance().streamerMode()) {
			PaintReveal(p, bounds, origin, before, motion->value(1.));
		}
	});
	motion->start([=] { layer->update(); }, 0., 1., kAppearanceDuration);
	motion->setFinishedCallback([=] { layer->deleteLater(); });
	layer->show();
	return true;
}

void InitLayout(not_null<Window::SessionController*> controller) {
	constexpr auto kLayout = "fluida-columns-initialized"_cs;
	auto &settings = Core::App().settings();
	if (!Enabled() || !controller->isPrimary() || settings.readPref<bool>(kLayout)) {
		return;
	}
	settings.writePref<bool>(kLayout, true);
	auto &columns = controller->columns();
	const auto &state = columns.state();
	const auto ratio = Core::Settings::DefaultDialogsWidthRatio();
	if (std::abs(state.dialogsWithChatWidthRatio - ratio) < 1e-6
		&& std::abs(state.dialogsNoChatWidthRatio - ratio) < 1e-6
		&& !state.tabbedSelectorSectionEnabled
		&& !state.thirdColumnWidth
		&& state.thirdSectionExtendedBy == -1) {
		columns.setThirdSectionInfoEnabled(false);
		columns.updateDialogsWidthRatio(.31, false);
	}
	Core::App().saveSettingsDelayed();
}

Page PageFor(not_null<Window::SectionMemento*> memento) {
	if (!Enabled()) {
		return Page::None;
	}
	const auto info = dynamic_cast<Info::Memento*>(memento.get());
	if (!info || !info->stackSize()) {
		return Page::None;
	}
	const auto content = info->content().get();
	if (const auto stories = dynamic_cast<Info::Stories::Memento*>(content)
		; stories && stories->myProfile() && ProfileCardEnabled()) {
		return Page::Profile;
	}
	return dynamic_cast<Info::Settings::Memento*>(content)
		? Page::Settings
		: Page::None;
}

Page PageFor(Window::SectionWidget *widget) {
	const auto section = dynamic_cast<PageSection*>(widget);
	return section ? section->page() : Page::None;
}

Info::WrapWidget *SettingsDetailsFor(not_null<Info::WrapWidget*> menu) {
	if (menu->wrap() != Info::Wrap::SettingsMenu) {
		return nullptr;
	}
	const auto section = dynamic_cast<PageSection*>(menu->parentWidget());
	return section ? section->details() : nullptr;
}

void BindSettingsButton(Ui::SettingsButton *button, Settings::Type target) {
	if (!button || !Enabled()) {
		return;
	}
	crl::on_main(button, [=] {
		auto parent = button->parentWidget();
		while (parent && !dynamic_cast<Info::WrapWidget*>(parent)) {
			parent = parent->parentWidget();
		}
		if (!parent) {
			return;
		}
		const auto details = SettingsDetailsFor(static_cast<Info::WrapWidget*>(parent));
		if (!details) {
			return;
		}
		const auto active = Ui::CreateChild<Ui::RpWidget>(button);
		active->setAttribute(Qt::WA_TransparentForMouseEvents);
		active->hide();
		button->sizeValue() | rpl::on_next([=](QSize size) {
			const auto inset = st::fluidaSidebarSkip;
			active->setGeometry(QRect(QPoint(), size).adjusted(inset, 0, -inset, 0));
		}, active->lifetime());
		const auto fade = active->lifetime().make_state<Ui::Animations::Simple>();
		active->paintRequest() | rpl::on_next([=] {
			auto p = Painter(active);
			auto hq = PainterHighQualityEnabler(p);
			p.setPen(Qt::NoPen);
			auto color = st::windowActiveTextFg->c;
			color.setAlphaF(.11 * fade->value(1.));
			p.setBrush(color);
			const auto radius = active->height() / 3.;
			p.drawRoundedRect(QRectF(active->rect()), radius, radius);
		}, active->lifetime());
		rpl::single(rpl::empty) | rpl::then(
			details->contentChanged()
		) | rpl::on_next([=] {
			const auto current = details->controller()->section();
			const auto show = current.type() == Info::Section::Type::Settings
				&& current.settingsType() == target;
			if (!button->isVisible()
				|| anim::Disabled()
				|| PowerSaving::On(PowerSaving::kAnimations)) {
				fade->stop();
				active->setVisible(show);
			} else if (show || !active->isHidden()) {
				const auto from = fade->value(active->isHidden() ? 0. : 1.);
				active->show();
				fade->start(
					[=] { active->update(); },
					from, show ? 1. : 0., kHighlightDuration, anim::easeOutCubic);
				fade->setFinishedCallback([=] { active->setVisible(show); });
			}
		}, active->lifetime());
	});
}

object_ptr<Window::SectionWidget> CreatePage(
		not_null<QWidget*> parent,
		not_null<Window::SessionController*> controller,
		not_null<Window::SectionMemento*> memento,
		const QRect &geometry) {
	return object_ptr<PageSection>(
		parent, controller, static_cast<Info::Memento*>(memento.get()), geometry);
}

} // namespace Ayu::Fluida
