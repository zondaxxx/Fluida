// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/ui/settings/settings_main.h"

#include "lang_auto.h"
#include "ayu/ui/settings/settings_appearance.h"
#include "ayu/ui/settings/settings_ayu.h"
#include "ayu/ui/settings/settings_chats.h"
#include "ayu/ui/settings/settings_filters.h"
#include "ayu/ui/settings/settings_general.h"
#include "ayu/ui/settings/settings_other.h"
#include "ayu/ui/ayu_logo.h"
#include "ayu/ui/fluida.h"
#include "ayu/ayu_settings.h"
#include "core/version.h"
#include "data/data_chat_participant_status.h"
#include "data/data_user.h"
#include "info/profile/info_profile_values.h"
#include "main/main_session.h"
#include "settings/sections/settings_information.h"
#include "settings/sections/settings_main.h"
#include "settings/settings_builder.h"
#include "settings/settings_common.h"
#include "ui/controls/userpic_button.h"
#include "ui/power_saving.h"
#include "ui/search_field_controller.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/fields/input_field.h"
#include "ui/widgets/labels.h"
#include "ui/wrap/slide_wrap.h"
#include "ui/wrap/vertical_layout.h"
#include "ui/painter.h"
#include "window/window_session_controller.h"
#include "window/window_session_controller_link_info.h"

#include "styles/style_ayu_settings.h"
#include "styles/style_layers.h"
#include "styles/style_menu_icons.h"
#include "styles/style_settings.h"

#include <QDesktopServices>

namespace Settings {

using namespace Builder;

namespace {

constexpr auto kAccountsDuration = crl::time(190);

void BuildLogo(SectionBuilder &builder) {
	builder.add([](const WidgetContext &ctx) -> SectionBuilder::WidgetToAdd {
		auto logo = object_ptr<Ui::RpWidget>(ctx.container);
		const auto logoRaw = logo.data();
		logoRaw->resize(
			st::settingsCloudPasswordIconSize,
			st::settingsCloudPasswordIconSize);
		logoRaw->setNaturalWidth(st::settingsCloudPasswordIconSize);
		logoRaw->paintRequest(
		) | rpl::on_next([=] {
			auto p = QPainter(logoRaw);
			const auto image = AyuAssets::currentAppLogoPad();
			if (!image.isNull()) {
				const auto size = st::settingsCloudPasswordIconSize;
				const auto scaled = image.scaled(
					size * style::DevicePixelRatio(),
					size * style::DevicePixelRatio(),
					Qt::KeepAspectRatio,
					Qt::SmoothTransformation);
				p.drawImage(QRect(0, 0, size, size), scaled);
			}
		}, logoRaw->lifetime());
		return { .widget = std::move(logo), .align = style::al_top };
	});
}

void BuildVersionInfo(SectionBuilder &builder) {
	builder.add([](const WidgetContext &ctx) -> SectionBuilder::WidgetToAdd {
		return {
			.widget = object_ptr<Ui::FlatLabel>(
				ctx.container,
				rpl::single(
					AppDisplayName.utf16() + u" v"_q
						+ QString::fromLatin1(AppVersionStr)),
				st::boxTitle),
			.align = style::al_top,
		};
	});

	builder.addSkip();

	builder.add([](const WidgetContext &ctx) -> SectionBuilder::WidgetToAdd {
		return {
			.widget = object_ptr<Ui::FlatLabel>(
				ctx.container,
				rpl::single(u"Fluida · Mono · Liquid Glass"_q),
				st::centeredBoxLabel),
			.align = style::al_top,
		};
	});
}

void BuildCategories(SectionBuilder &builder) {
	builder.addSkip();
	builder.addSkip();
	builder.addSkip();
	builder.addSkip();
	builder.addDivider();
	builder.addSkip();

	builder.addSubsectionTitle(tr::ayu_CategoriesHeader());

	builder.addSectionButton({
		.title = tr::ayu_CategoryGhostMode(),
		.targetSection = AyuGhost::Id(),
		.icon = { &st::menuIconGroupReactions },
	});
	builder.addSectionButton({
		.title = tr::ayu_CategoryFilters(),
		.targetSection = AyuFilters::Id(),
		.icon = { &st::menuIconTagFilter },
	});
	builder.addSectionButton({
		.title = tr::ayu_CategoryGeneral(),
		.targetSection = AyuGeneral::Id(),
		.icon = { &st::menuIconShowAll },
	});
	builder.addSectionButton({
		.title = tr::ayu_CategoryAppearance(),
		.targetSection = AyuAppearance::Id(),
		.icon = { &st::menuIconPalette },
	});
	builder.addSectionButton({
		.title = tr::ayu_CategoryChats(),
		.targetSection = AyuChats::Id(),
		.icon = { &st::menuIconChatBubble },
	});
	builder.addSectionButton({
		.title = tr::ayu_CategoryOther(),
		.targetSection = AyuOther::Id(),
		.icon = { &st::menuIconFave },
	});
}

void BuildLinks(SectionBuilder &builder) {
	builder.addSkip();
	builder.addDivider();
	builder.addSkip();

	builder.addSubsectionTitle(tr::ayu_LinksHeader());

	const auto controller = builder.controller();

	builder.addButton({
		.id = u"ayu/channel"_q,
		.title = tr::ayu_LinksChannel(),
		.icon = { &st::menuIconChannel },
		.label = rpl::single(u"@ayugram"_q),
		.onClick = [=] {
			controller->showPeerByLink(Window::PeerByLinkInfo{
				.usernameOrId = u"ayugram"_q,
			});
		},
	});
	builder.addButton({
		.id = u"ayu/chat"_q,
		.title = tr::ayu_LinksChats(),
		.icon = { &st::menuIconChats },
		.label = rpl::single(u"@ayugramchat"_q),
		.onClick = [=] {
			controller->showPeerByLink(Window::PeerByLinkInfo{
				.usernameOrId = u"ayugramchat"_q,
			});
		},
	});
	builder.addButton({
		.id = u"ayu/crowdin"_q,
		.title = tr::ayu_LinksTranslate(),
		.icon = { &st::menuIconTranslate },
		.label = rpl::single(u"Crowdin"_q),
		.onClick = [=] {
			QDesktopServices::openUrl(
				QUrl(u"https://translate.ayugram.one"_q));
		},
	});
	builder.addButton({
		.id = u"ayu/website"_q,
		.title = tr::ayu_LinksDocumentation(),
		.icon = { &st::menuIconIpAddress },
		.label = rpl::single(u"docs.ayugram.one"_q),
		.onClick = [=] {
			QDesktopServices::openUrl(
				QUrl(u"https://docs.ayugram.one"_q));
		},
	});

	builder.addSkip();
}

const auto kMeta = BuildHelper({
	.id = AyuMain::Id(),
	.parentId = MainId(),
	.title = &tr::ayu_AyuPreferences,
	.icon = &st::menuIconPremium,
}, [](SectionBuilder &builder) {
	BuildLogo(builder);
	builder.addSkip();
	BuildVersionInfo(builder);
	if (!Ayu::Fluida::Enabled()) {
		BuildCategories(builder);
	}
	BuildLinks(builder);
});

} // namespace

rpl::producer<QString> AyuMain::title() {
	return rpl::single(QString());
}

AyuMain::AyuMain(
		QWidget *parent,
		not_null<Window::SessionController*> controller)
: Section(parent, controller) {
	setupContent();
}

void AyuMain::setupContent() {
	const auto content = Ui::CreateChild<Ui::VerticalLayout>(this);
	build(content, kMeta.build);
	Ui::ResizeFitChild(this, content);
}

Type AyuMainId() {
	return AyuMain::Id();
}

not_null<Ui::UserpicButton*> AddFluidaAccounts(
		not_null<Ui::VerticalLayout*> parent,
		not_null<Window::SessionController*> controller) {
	const auto user = controller->session().user();
	const auto header = parent->add(object_ptr<Ui::FixedHeightWidget>(
		parent, st::fluidaAccountHeight));
	const auto button = Ui::CreateChild<Ui::AbstractButton>(header);
	button->setPointerCursor(true);
	button->setIsMenuButton(true);
	button->setAccessibleName(tr::lng_premium_double_limits_subtitle_accounts(tr::now));
	const auto photo = Ui::CreateChild<Ui::UserpicButton>(
		header,
		controller,
		user,
		Ui::UserpicButton::Role::OpenPhoto,
		Ui::UserpicButton::Source::PeerPhoto,
		st::fluidaAccountPhoto);
	header->sizeValue() | rpl::on_next([=](QSize size) {
		button->setGeometry(QRect(QPoint(), size));
		photo->moveToLeft(st::fluidaAccountInset, (size.height() - photo->height()) / 2);
	}, header->lifetime());

	const auto list = parent->add(object_ptr<Ui::SlideWrap<Ui::VerticalLayout>>(
		parent, object_ptr<Ui::VerticalLayout>(parent)));
	list->setDuration(kAccountsDuration)->hide(anim::type::instant);
	list->ease = anim::easeOutCubic;
	const auto arrow = header->lifetime().make_state<Ui::Animations::Simple>();
	const auto toggle = [=](bool expanded) {
		const auto from = arrow->value(list->toggled() ? 1. : 0.);
		const auto instant = anim::Disabled()
			|| PowerSaving::On(PowerSaving::kAnimations)
			|| AyuSettings::getInstance().streamerMode();
		list->toggle(expanded, instant ? anim::type::instant : anim::type::normal);
		if (instant) {
			arrow->stop();
			button->update();
		} else {
			arrow->start([=] { button->update(); },
				from, expanded ? 1. : 0., kAccountsDuration, anim::easeOutCubic);
		}
	};
	button->setClickedCallback([=] {
		if (AyuSettings::getInstance().streamerMode()) {
			return;
		}
		if (!list->entity()->count()) {
			auto events = SetupAccounts(list->entity(), controller);
			std::move(events.closeRequests) | rpl::on_next([=] {
				toggle(false);
			}, header->lifetime());
		}
		toggle(!list->toggled());
	});
	AyuSettings::getInstance().streamerModeValue() | rpl::on_next([=](bool hidden) {
		if (hidden) {
			toggle(false);
		}
		photo->setVisible(!hidden);
		button->setDisabled(hidden);
		button->update();
	}, header->lifetime());
	rpl::merge(
		Info::Profile::NameValue(user) | rpl::to_empty,
		Info::Profile::UsernameValue(user) | rpl::to_empty
	) | rpl::on_next([=] { button->update(); }, header->lifetime());
	button->paintOn([=](QPainter &p) {
		const auto inset = st::fluidaAccountInset;
		const auto gap = st::fluidaAccountGap;
		const auto middle = button->height() / 2;
		const auto hidden = AyuSettings::getInstance().streamerMode();
		const auto hq = PainterHighQualityEnabler(p);
		if (!hidden && (button->isOver() || button->hasFocus() || button->isDown())) {
			const auto padding = inset - gap;
			p.setPen(Qt::NoPen);
			p.setBrush(button->isDown() ? st::windowBgRipple : st::windowBgOver);
			p.drawRoundedRect(button->rect().adjusted(padding, padding, -padding, -padding),
				st::fluidaAccountRadius, st::fluidaAccountRadius);
		}
		const auto side = st::fluidaAccountArrow;
		const auto x = inset + photo->width() + gap;
		const auto width = std::max(0, button->width() - x - inset - gap - side * 2);
		const auto top = middle - (st::fluidaAccountName->height
			+ st::normalFont->height + st::fluidaAccountTextGap) / 2;
		const auto title = hidden ? tr::lng_settings_my_account(tr::now) : user->name();
		const auto subtitle = (hidden || user->username().isEmpty())
			? tr::lng_premium_double_limits_subtitle_accounts(tr::now)
			: u'@' + user->username();
		p.setPen(st::windowBoldFg);
		p.setFont(st::fluidaAccountName);
		p.drawText(QRect(x, top, width, st::fluidaAccountName->height),
			Qt::AlignVCenter, st::fluidaAccountName->elided(title, width));
		p.setPen(st::windowSubTextFg);
		p.setFont(st::normalFont);
		p.drawText(QRect(x, button->height() - top - st::normalFont->height,
			width, st::normalFont->height),
			Qt::AlignVCenter, st::normalFont->elided(subtitle, width));
		if (hidden) {
			st::menuIconProfile.paintInCenter(p, photo->geometry());
			return;
		}
		p.translate(button->width() - inset - side, middle);
		p.rotate(90. * arrow->value(list->toggled() ? 1. : 0.));
		p.setPen(QPen(st::windowSubTextFg->c, st::lineWidth * 1.5,
			Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
		p.drawLine(-side / 2, -side, side / 2, 0);
		p.drawLine(side / 2, 0, -side / 2, side);
	});
	return photo;
}

SectionSearchRow CreateFluidaSearchRow(not_null<QWidget*> parent) {
	auto search = std::make_unique<Ui::SearchFieldController>(QString());
	const auto row = Ui::CreateChild<Ui::FixedHeightWidget>(
		parent, st::fluidaSearchRowHeight);
	const auto field = search->createField(row, st::fluidaSettingsQuery).release();
	const auto icon = Ui::CreateChild<Ui::RpWidget>(field);
	icon->setAttribute(Qt::WA_TransparentForMouseEvents);
	icon->paintOn([=](QPainter &p) {
		st::fluidaQueryIcon.paintInCenter(p, icon->rect());
	});
	const auto clear = Ui::CreateChild<Ui::CrossButton>(row, st::fluidaQueryClear);
	clear->setAccessibleName(tr::lng_sr_clear_search(tr::now));
	clear->setClickedCallback([=] { field->setText(QString()); });
	search->queryValue() | rpl::on_next([=](const QString &query) {
		clear->toggle(!query.isEmpty(), anim::type::normal);
	}, row->lifetime());
	clear->finishAnimating();
	row->widthValue() | rpl::on_next([=](int width) {
		const auto inset = st::fluidaSearchRowInset;
		const auto top = (row->height() - field->height()) / 2;
		field->setGeometry(inset, top, std::max(0, width - 2 * inset), field->height());
		icon->setGeometryToLeft(0, 0, st::fluidaSettingsQuery.textMargins.left(), field->height());
		clear->moveToRight(inset, (row->height() - clear->height()) / 2);
	}, row->lifetime());
	row->show();
	return { std::move(search), row, field };
}

} // namespace Settings
