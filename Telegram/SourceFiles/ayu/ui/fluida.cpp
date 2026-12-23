#include "ayu/ui/fluida.h"

#include "ayu/ayu_settings.h"
#include "ayu/data/ayu_database.h"
#include "ayu/ui/fluida_updater.h"
#include "base/timer.h"
#include "core/application.h"
#include "core/core_settings.h"
#include "data/data_histories.h"
#include "data/data_session.h"
#include "history/history.h"
#include "main/main_account.h"
#include "main/main_domain.h"
#include "main/main_session.h"
#include "platform/platform_specific.h"
#include "rpl/event_stream.h"
#include "rpl/variable.h"
#include "storage/localstorage.h"
#include "window/themes/window_theme.h"
#include "window/themes/window_theme_editor.h"
#include "window/themes/window_theme_editor_box.h"
#include "window/window_controller.h"
#include "window/window_session_controller.h"

#include <QtCore/QFile>
#include <QtCore/QMap>
#include <QtGui/QGuiApplication>
#include <QtGui/QPixmapCache>

namespace Ayu::Fluida {
namespace {

namespace Theme = Window::Theme;

constexpr auto kProfileCard = "fluida-profile-card"_cs;
constexpr auto kProfileBadge = "fluida-profile-badge"_cs;
constexpr auto kPostPaging = "fluida-post-paging"_cs;
constexpr auto kDimming = "fluida-dimming"_cs;
constexpr auto kMemorySaver = "fluida-memory-saver"_cs;
constexpr auto kPixmapCacheLimitKb = 12 * 1024;
constexpr auto kMaxIdleLoadedHistories = 12;
constexpr auto kMemoryTrimInterval = 5 * 60 * crl::time(1000);
constexpr auto kMemoryTrimAfterHideDelay = 5 * crl::time(1000);
auto CurrentDimming = 0;

[[nodiscard]] auto &ProfileUpdates() {
	static auto value = rpl::event_stream<>();
	return value;
}

[[nodiscard]] auto &Selection() {
	static auto value = rpl::variable<std::optional<Appearance>>();
	return value;
}

[[nodiscard]] std::optional<Appearance> FromTheme(const Theme::Object &theme) {
	const auto &path = theme.pathAbsolute;
	if (!path.startsWith(u":/fluida/preset/"_q)) {
		return std::nullopt;
	}
	const auto values = path.mid(u":/fluida/preset/"_q.size()).split(u'/');
	if (values.size() != 3) {
		return std::nullopt;
	}
	const auto mode = values[0].toInt();
	const auto wallpaper = values[1].toInt();
	const auto accent = values[2].toInt();
	if ((mode != int(Mode::Mono) && mode != int(Mode::Glass))
		|| (wallpaper != int(Wallpaper::Doodles)
			&& wallpaper != int(Wallpaper::Mountains)
			&& wallpaper != int(Wallpaper::Mesh))
		|| accent < 0 || accent >= int(kAccents.size())) {
		return std::nullopt;
	}
	return Appearance{ Mode(mode), Wallpaper(wallpaper), accent };
}

[[nodiscard]] QByteArray Palette(Appearance appearance, bool night) {
	const auto source = Theme::ReadPaletteContent(
		night ? u":/gui/night-green.tdesktop-theme"_q : u":/gui/day-blue.tdesktop-theme"_q);
	if (!source) {
		return {};
	}
	const auto accent = QColor::fromRgb(kAccents[appearance.accent]);
	const auto ink = QByteArray("#111315");
	auto colors = QMap<QByteArray, QByteArray>();
	const auto set = [&](QByteArray names, const QByteArray &color) {
		for (const auto &name : names.split(' ')) {
			colors.insert(name, color);
		}
	};
	set("activeButtonBg windowBgActive dialogsUnreadBg dialogsUnreadBgOver "
		"dialogsVerifiedIconBg dialogsVerifiedIconBgOver profileVerifiedCheckBg "
		"dialogsUnreadBgActive sideBarBadgeBg sideBarBadgeBgActive "
		"msgOutBg historyFileOutIconFg historyFileOutRadialFg",
		accent.name().toLatin1());
	set("activeButtonBgOver", accent.darker(108).name().toLatin1());
	set("activeButtonBgRipple dialogsRippleBgActive",
		accent.darker(123).name().toLatin1());
	set("windowActiveTextFg lightButtonFg lightButtonFgOver activeLineFg "
		"dialogsSentIconFg dialogsSentIconFgActive dialogsTextFgService "
		"dialogsSentIconFgOver historyLinkInFg historyUnreadBarFg "
		"historySendIconFg historySendIconFgOver historyReplyIconFg "
		"msgInReplyBarColor msgInServiceFg msgWaveformInActive "
		"sideBarIconFgActive sideBarTextFgActive sliderBgActive",
		accent.name().toLatin1());
	set("activeButtonFg activeButtonFgOver activeButtonSecondaryFg "
		"dialogsVerifiedIconFg dialogsVerifiedIconFgOver profileVerifiedCheckFg "
		"activeButtonSecondaryFgOver sideBarBadgeFg dialogsUnreadFg "
		"dialogsUnreadFgOver dialogsUnreadFgActive historyTextOutFg "
		"historyFileNameOutFg historyOutIconFg historySendingOutIconFg "
		"msgOutServiceFg msgOutReplyBarColor msgOutMonoFg msgFileOutBg "
		"msgFileThumbLinkOutFg msgWaveformOutActive historyCallArrowOutFg",
		ink);
	set("historyLinkOutFg", "#144169");
	set("msgOutDateFg mediaOutFg", "#363D40");
	set("msgWaveformOutInactive", "#11131572");
	set("msgOutShadow msgInShadow", "#00000000");
	set("msgServiceBg", "#0B0B0FC9");
	set("msgServiceFg", "#FFFFFF");
	set("dialogsBgActive sideBarBgActive", QColor::fromRgbF(
		.086 + .12 * accent.redF(),
		.086 + .12 * accent.greenF(),
		.094 + .12 * accent.blueF()).name().toLatin1());
	set("dialogsNameFgActive dialogsChatIconFgActive dialogsTextFgActive "
		"dialogsDateFgActive dialogsTextFgServiceActive",
		"#F5F5F7");
	set("windowBg dialogsBg titleBg titleBgActive topBarBg lightButtonBg "
		"boxBg boxSearchBg contactsBg historyUnreadBarBg", "#1A1A1D");
	set("windowFg windowFgOver windowBoldFg windowBoldFgOver "
		"dialogsNameFg historyTextInFg", "#F8F8F9");
	set("windowBgOver dialogsBgOver menuBgOver lightButtonBgOver "
		"filterInputInactiveBg filterInputActiveBg msgInBg", "#27272B");
	set("windowBgRipple dialogsRippleBg menuBgRipple filterInputBorderFg "
		"lightButtonBgRipple menuSeparatorFg", "#343438");
	set("windowSubTextFg windowSubTextFgOver dialogsTextFg dialogsDateFg "
		"dialogsTextFgOver dialogsDateFgOver msgInDateFg menuIconFg "
		"sideBarIconFg sideBarTextFg historyComposeIconFg", "#B6B6BD");
	set("menuBg historyComposeAreaBg historyComposeButtonBg", "#202023");
	set("sideBarBg emojiPanCategories", "#111113");
	set("menuIconFgOver historyComposeIconFgOver", "#FAFAFA");
	set("msgInBgSelected msgOutBgSelected", "#365268");
	set("dialogsUnreadBgMuted dialogsUnreadBgMutedOver "
		"dialogsUnreadBgMutedActive", "#B4B4BD");
	if (!night) {
		const auto link = accent.darker(214).name().toLatin1();
		set("windowBg dialogsBg titleBg titleBgActive topBarBg lightButtonBg "
			"boxBg boxSearchBg contactsBg historyUnreadBarBg", "#FCFCFA");
		set("windowFg windowFgOver windowBoldFg windowBoldFgOver "
			"dialogsNameFg historyTextInFg dialogsNameFgActive dialogsChatIconFgActive "
			"dialogsTextFgActive dialogsDateFgActive dialogsTextFgServiceActive", ink);
		set("windowBgOver dialogsBgOver menuBgOver lightButtonBgOver "
			"filterInputInactiveBg filterInputActiveBg sideBarBg emojiPanCategories", "#ECEDEB");
		set("windowBgRipple dialogsRippleBg menuBgRipple filterInputBorderFg "
			"lightButtonBgRipple menuSeparatorFg", "#DEE0DF");
		set("windowSubTextFg windowSubTextFgOver dialogsTextFg dialogsDateFg "
			"dialogsTextFgOver dialogsDateFgOver msgInDateFg menuIconFg "
			"sideBarIconFg sideBarTextFg historyComposeIconFg", "#60636A");
		set("menuBg historyComposeAreaBg historyComposeButtonBg msgInBg", "#FFFFFF");
		set("menuIconFgOver historyComposeIconFgOver", ink);
		set("dialogsBgActive sideBarBgActive", QColor::fromRgbF(
			.68 + .29 * accent.redF(),
			.68 + .29 * accent.greenF(),
			.68 + .29 * accent.blueF()).name().toLatin1());
		set("windowActiveTextFg lightButtonFg lightButtonFgOver activeLineFg "
			"dialogsSentIconFg dialogsSentIconFgActive dialogsTextFgService "
			"dialogsSentIconFgOver historyLinkInFg historyUnreadBarFg "
			"historySendIconFg historySendIconFgOver historyReplyIconFg "
			"msgInReplyBarColor msgInServiceFg msgWaveformInActive "
			"sideBarIconFgActive sideBarTextFgActive sliderBgActive", link);
		set("msgInBgSelected msgOutBgSelected", "#C6DFEF");
	}
	auto result = QByteArray();
	const auto add = [&](const QByteArray &name, const QByteArray &value) {
		result += name + ": " + value + ";\n";
	};
	const auto ok = Theme::ReadPaletteValues(*source, [&](
			QLatin1String key,
			QLatin1String value) {
		const auto name = QByteArray(key.data(), key.size());
		const auto replacement = colors.take(name);
		add(name, replacement.isEmpty()
			? QByteArray(value.data(), value.size())
			: replacement);
		return true;
	});
	for (auto i = colors.cbegin(); i != colors.cend(); ++i) {
		add(i.key(), i.value());
	}
	return ok ? result : QByteArray();
}

} // namespace

void Start(rpl::lifetime &lifetime) {
	using Update = Theme::BackgroundUpdate;
	CurrentDimming = std::clamp(Core::App().settings().readPref<int>(
		kDimming,
		0), 0, 80);
	QPixmapCache::setCacheLimit(kPixmapCacheLimitKb);
	Selection() = FromTheme(Theme::Background()->themeObject());
	Theme::Background()->updates(
	) | rpl::on_next([](const Update &update) {
		if (update.type != Update::Type::ApplyingTheme) {
			return;
		}
		QPixmapCache::clear();
		const auto previous = Selection().current();
		const auto next = FromTheme(Theme::Background()->themeObject());
		Selection() = next;
		if (next && (!previous || previous->mode != next->mode)) {
			AyuSettings::getInstance().setLiquidGlass(next->mode != Mode::Mono);
		}
	}, lifetime);
	const auto periodic = lifetime.make_state<base::Timer>([] {
		if (MemorySaverEnabled()) {
			TrimMemoryNow();
		}
	});
	periodic->callEach(kMemoryTrimInterval);
	const auto hideTrim = lifetime.make_state<base::Timer>([] {
		if (MemorySaverEnabled()) {
			TrimMemoryNow();
		}
	});
	const auto stateConnection = QObject::connect(
		qApp,
		&QGuiApplication::applicationStateChanged,
		qApp,
		[=](Qt::ApplicationState state) {
			if (state == Qt::ApplicationActive) {
				hideTrim->cancel();
			} else if (MemorySaverEnabled()) {
				hideTrim->callOnce(kMemoryTrimAfterHideDelay);
			}
		});
	lifetime.add([=] {
		QObject::disconnect(stateConnection);
		hideTrim->cancel();
		periodic->cancel();
	});
	ScheduleStartupUpdateCheck();
	const auto &path = Theme::Background()->themeObject().pathAbsolute;
	const auto first = !Local::oldSettingsVersion() && Theme::IsEmbeddedTheme(path);
	const auto legacy = !Enabled() && path.startsWith(u":/fluida/preset/"_q);
	if ((first || legacy) && !Apply(Preset(Mode::Mono), Theme::IsNightMode())) {
		LOG(("Fluida: could not initialize Mono."));
	}
}

bool Enabled() {
	return Selection().current().has_value();
}

bool Mono() {
	return Enabled() && Current().mode == Mode::Mono;
}

int Dimming() {
	return CurrentDimming;
}

bool PostPagingEnabled() {
	return Enabled() && Core::App().settings().readPref<bool>(kPostPaging, false);
}

void SetPostPagingEnabled(bool enabled) {
	Core::App().settings().writePref<bool>(kPostPaging, enabled);
}

bool MemorySaverEnabled() {
	return Core::App().settings().readPref<bool>(kMemorySaver, true);
}

void SetMemorySaverEnabled(bool enabled) {
	Core::App().settings().writePref<bool>(kMemorySaver, enabled);
}

void TrimMemoryNow() {
	auto keep = base::flat_set<not_null<History*>>();
	Core::App().enumerateWindows([&](not_null<Window::Controller*> window) {
		if (const auto session = window->sessionController()) {
			if (const auto history = session->activeChatCurrent().history()) {
				keep.emplace(history);
				if (const auto migrated = history->migrateFrom()) {
					keep.emplace(migrated);
				}
			}
		}
	});
	for (const auto &[index, account] : Core::App().domain().accounts()) {
		if (account->sessionExists()) {
			account->session().data().histories().unloadInactive(
				keep,
				kMaxIdleLoadedHistories);
		}
	}
	AyuDatabase::shrinkMemory();
	QPixmapCache::clear();
	Platform::TrimMemory();
}

bool SwitchLightMode(bool night) {
	return Enabled() && Apply(Current(), night);
}

bool ProfileCardEnabled() {
	return Enabled() && Core::App().settings().readPref<bool>(kProfileCard, true);
}

bool ProfileBadgeEnabled() {
	return Core::App().settings().readPref<bool>(kProfileBadge, false);
}

void SetProfileCardEnabled(bool enabled) {
	Core::App().settings().writePref<bool>(kProfileCard, enabled);
	ProfileUpdates().fire({});
}

void SetProfileBadgeEnabled(bool enabled) {
	Core::App().settings().writePref<bool>(kProfileBadge, enabled);
	ProfileUpdates().fire({});
}

rpl::producer<> ProfileChanges() {
	return rpl::merge(Changes(), ProfileUpdates().events());
}

Appearance Current() {
	return Selection().current().value_or(Appearance());
}

Appearance Preset(Mode mode) {
	switch (mode) {
	case Mode::Mono: return {};
	case Mode::Glass: return { mode, Wallpaper::Mountains, 4 };
	}
	Unexpected("Mode in Fluida::Preset.");
}

QString WallpaperPath(Wallpaper wallpaper) {
	switch (wallpaper) {
	case Wallpaper::Doodles: return u":/fluida/Doodles.png"_q;
	case Wallpaper::Mountains: return u":/fluida/Mountains.png"_q;
	case Wallpaper::Mesh: return u":/fluida/Mono.png"_q;
	}
	Unexpected("Wallpaper in Fluida::WallpaperPath.");
}

rpl::producer<> Changes() {
	return Selection().changes() | rpl::to_empty;
}

bool Apply(
		Appearance appearance,
		bool night,
		PaperChoice paper,
		int dimming) {
	if (Theme::Background()->editingTheme() || Theme::AreTestingTheme()) {
		return false;
	}
	const auto restore = (paper != PaperChoice::Preset)
		&& (night != Theme::IsNightMode());
	auto keep = (paper != PaperChoice::Preset)
		&& Theme::IsNonDefaultBackground();
	if (restore) {
		if (const auto saved = FromTheme(Local::ReadThemeContent(night))) {
			appearance.wallpaper = saved->wallpaper;
			keep = keep && (paper == PaperChoice::Current);
		}
	}
	const auto wallpaper = WallpaperPath(appearance.wallpaper);
	auto file = QFile(wallpaper);
	const auto palette = Palette(appearance, night);
	if (palette.isEmpty() || !file.open(QIODevice::ReadOnly)) {
		return false;
	}
	auto preview = std::make_unique<Theme::Preview>();
	preview->object.pathAbsolute = u":/fluida/preset/%1/%2/%3"_q
		.arg(int(appearance.mode))
		.arg(int(appearance.wallpaper))
		.arg(appearance.accent);
	preview->object.content = Theme::CollectForExport(Theme::ParsedTheme{
		.palette = palette,
		.background = file.readAll(),
		.isPng = wallpaper.endsWith(u".png"_q),
	});
	if (!Theme::LoadFromContent(
			preview->object.content,
			&preview->instance,
			&preview->instance.cached)) {
		return false;
	}
	if (keep) {
		Theme::Background()->setThemeData(
			base::take(preview->instance.background),
			preview->instance.tiled);
	}
	if (CurrentDimming != dimming) {
		CurrentDimming = dimming;
		Core::App().settings().writePref<int>(kDimming, dimming);
	}
	Theme::SetNightModeValue(night);
	Theme::Apply(std::move(preview), restore);
	Theme::KeepApplied();
	Core::App().saveSettings();
	return true;
}

} // namespace Ayu::Fluida
