// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/features/tasks/tasks_key.h"

#include "settings.h"

#include <QtCore/QFile>
#include <QtCore/QSaveFile>

#ifdef Q_OS_WIN
#include <windows.h>
#include <wincrypt.h>
#endif // Q_OS_WIN

namespace Ayu::Tasks {
namespace {

[[nodiscard]] QString KeyPath() {
	return cWorkingDir() + u"tdata/ayu_tasks_key"_q;
}

#ifdef Q_OS_WIN
[[nodiscard]] QByteArray Transform(QByteArray bytes, bool encrypt) {
	auto input = DATA_BLOB();
	input.cbData = DWORD(bytes.size());
	input.pbData = reinterpret_cast<BYTE*>(bytes.data());
	auto output = DATA_BLOB();
	const auto success = encrypt
		? CryptProtectData(
			&input,
			nullptr,
			nullptr,
			nullptr,
			nullptr,
			CRYPTPROTECT_UI_FORBIDDEN,
			&output)
		: CryptUnprotectData(
			&input,
			nullptr,
			nullptr,
			nullptr,
			nullptr,
			CRYPTPROTECT_UI_FORBIDDEN,
			&output);
	if (!success) {
		return {};
	}
	const auto result = QByteArray(
		reinterpret_cast<const char*>(output.pbData),
		int(output.cbData));
	LocalFree(output.pbData);
	return result;
}
#else // Q_OS_WIN
[[nodiscard]] QByteArray Transform(QByteArray bytes, bool encrypt) {
	// No secure storage implemented here, so the key is not saved.
	return {};
}
#endif // Q_OS_WIN

} // namespace

QString LoadKey() {
	auto file = QFile(KeyPath());
	if (!file.open(QIODevice::ReadOnly)) {
		return QString();
	}
	const auto encrypted = file.readAll();
	return encrypted.isEmpty()
		? QString()
		: QString::fromUtf8(Transform(encrypted, false));
}

bool SaveKey(const QString &key) {
	const auto encrypted = Transform(key.toUtf8(), true);
	if (encrypted.isEmpty()) {
		return false;
	}
	auto file = QSaveFile(KeyPath());
	return file.open(QIODevice::WriteOnly)
		&& (file.write(encrypted) == encrypted.size())
		&& file.commit();
}

} // namespace Ayu::Tasks
