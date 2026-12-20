// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#pragma once

namespace Ayu::Tasks {

// The Claude API key never leaves this computer except in requests
// to api.anthropic.com. On disk it is encrypted for the current Windows user.
[[nodiscard]] QString LoadKey();
[[nodiscard]] bool SaveKey(const QString &key);

} // namespace Ayu::Tasks
