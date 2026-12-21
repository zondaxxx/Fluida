#include "ayu/ui/fluida_updater.h"

#include "core/application.h"
#include "lang/lang_instance.h"
#include "ui/boxes/confirm_box.h"
#include "ui/toast/toast.h"
#include "window/window_controller.h"
#include "window/window_session_controller.h"

#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QPointer>
#include <QtCore/QTimer>
#include <QtCore/QUrl>
#include <QtGui/QDesktopServices>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>

#include <array>

namespace Ayu::Fluida {
namespace {

constexpr auto kLatestReleaseUrl =
	"https://api.github.com/repos/zondaxxx/Fluida/releases/latest";
constexpr auto kStartupCheckDelayMs = 15000;

[[nodiscard]] bool IsRussianUi() {
	return Lang::GetInstance().id().startsWith(u"ru"_q);
}

[[nodiscard]] bool ParseVersion(
		QStringView tag,
		std::array<int, 3> &out) {
	if (tag.startsWith(u'v') || tag.startsWith(u'V')) {
		tag = tag.mid(1);
	}
	const auto dash = tag.indexOf(u'-');
	if (dash >= 0) {
		return false;
	}
	const auto parts = tag.split(u'.');
	if (parts.size() != 3) {
		return false;
	}
	for (auto i = 0; i != 3; ++i) {
		if (parts[i].isEmpty()) {
			return false;
		}
		auto ok = false;
		const auto value = parts[i].toInt(&ok);
		if (!ok || value < 0) {
			return false;
		}
		out[i] = value;
	}
	return true;
}

[[nodiscard]] QString Tr(const char *en, const char *ru) {
	return IsRussianUi() ? QString::fromUtf8(ru) : QString::fromUtf8(en);
}

} // namespace

bool IsNewerReleaseTag(QStringView latestTag, QStringView currentTag) {
	auto latest = std::array<int, 3>();
	auto current = std::array<int, 3>();
	if (!ParseVersion(latestTag, latest) || !ParseVersion(currentTag, current)) {
		return false;
	}
	return latest > current;
}

void CheckForUpdates(Window::SessionController *controller, bool manual) {
	static auto manager = new QNetworkAccessManager(&Core::App());
	static auto inFlight = false;
	if (inFlight) {
		return;
	}
	inFlight = true;

	auto request = QNetworkRequest(QUrl(QString::fromLatin1(kLatestReleaseUrl)));
	request.setHeader(
		QNetworkRequest::UserAgentHeader,
		u"Fluida/"_q + QString::fromLatin1(kFluidaReleaseTag));
	request.setRawHeader("Accept", "application/vnd.github+json");
	request.setTransferTimeout(10000);

	const auto reply = manager->get(request);
	const auto weak = controller ? base::make_weak(controller) : nullptr;
	QObject::connect(reply, &QNetworkReply::finished, reply, [=] {
		inFlight = false;
		reply->deleteLater();

		const auto target = weak
			? weak.get()
			: Core::App().activePrimaryWindow()
				? Core::App().activePrimaryWindow()->sessionController()
				: nullptr;
		if (reply->error() != QNetworkReply::NoError) {
			if (manual && target) {
				target->showToast(Tr(
					"Could not check for updates.",
					"Не удалось проверить обновления."));
			}
			return;
		}
		const auto doc = QJsonDocument::fromJson(reply->readAll());
		if (!doc.isObject()) {
			return;
		}
		const auto obj = doc.object();
		const auto tag = obj.value(u"tag_name"_q).toString();
		const auto url = obj.value(u"html_url"_q).toString();
		if (tag.isEmpty() || url.isEmpty()) {
			return;
		}
		if (!IsNewerReleaseTag(tag, QString::fromLatin1(kFluidaReleaseTag))) {
			if (manual && target) {
				target->showToast(Tr(
					"Fluida is up to date.",
					"У вас последняя версия Fluida."));
			}
			return;
		}
		if (!target) {
			return;
		}
		const auto text = Tr(
			"Fluida %1 is available. Open the release page to download?",
			"Вышла Fluida %1. Открыть страницу релиза для скачивания?").arg(tag);
		target->show(Ui::MakeConfirmBox({
			.text = text,
			.confirmed = [=](Fn<void()> &&close) {
				QDesktopServices::openUrl(QUrl(url));
				close();
			},
			.confirmText = Tr("Download", "Скачать"),
		}));
	});
}

void ScheduleStartupUpdateCheck() {
	static auto scheduled = false;
	if (scheduled) {
		return;
	}
	scheduled = true;
	QTimer::singleShot(kStartupCheckDelayMs, &Core::App(), [] {
		CheckForUpdates(nullptr, false);
	});
}

} // namespace Ayu::Fluida
