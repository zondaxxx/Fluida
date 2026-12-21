#pragma once

#include "rpl/lifetime.h"
#include "rpl/producer.h"

#include <array>
#include <string_view>

namespace Ayu::Fluida {

inline constexpr auto kStyleChosen = std::string_view("fluida-style-chosen-v2");

enum class Mode {
	Mono = 0,
	Glass = 2,
};

enum class Wallpaper {
	Doodles,
	Mountains,
	Mesh = 4,
};

enum class PaperChoice {
	Automatic,
	Preset,
	Current,
};

struct Appearance {
	Mode mode = Mode::Mono;
	Wallpaper wallpaper = Wallpaper::Doodles;
	int accent = 0;

	bool operator==(const Appearance &) const = default;
};

inline constexpr auto kAccents = std::array{
	0xD6FA59, 0xFFCA65, 0xFF8773, 0xFFA6C2, 0xB4A5FF, 0x85CBFF, 0x68E2C2,
};

void Start(rpl::lifetime &lifetime);
[[nodiscard]] bool MemorySaverEnabled();
void SetMemorySaverEnabled(bool enabled);
void TrimMemoryNow();
[[nodiscard]] bool Enabled();
[[nodiscard]] bool Mono();
[[nodiscard]] int Dimming();
[[nodiscard]] bool SwitchLightMode(bool night);
[[nodiscard]] bool PostPagingEnabled();
void SetPostPagingEnabled(bool enabled);
[[nodiscard]] bool ProfileCardEnabled();
[[nodiscard]] bool ProfileBadgeEnabled();
void SetProfileCardEnabled(bool enabled);
void SetProfileBadgeEnabled(bool enabled);
[[nodiscard]] rpl::producer<> ProfileChanges();
[[nodiscard]] Appearance Current();
[[nodiscard]] Appearance Preset(Mode mode);
[[nodiscard]] QString WallpaperPath(Wallpaper wallpaper);
[[nodiscard]] rpl::producer<> Changes();
[[nodiscard]] bool Apply(
	Appearance appearance,
	bool night,
	PaperChoice paper = PaperChoice::Automatic,
	int dimming = Dimming());

} // namespace Ayu::Fluida
