// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#pragma once

namespace Ayu::Tasks {

enum class ExtractError {
	None,
	Network,
	BadKey,
	Forbidden,
	Billing,
	RateLimit,
	Refused,
	Other,
};

struct Extracted {
	QString title;
	TimeId due = 0; // Zero if the message has no usable date.
	ExtractError error = ExtractError::None;
};

// Asks Claude Sonnet for a task title and a due date.
// The callback is always called once, on the main thread.
void Extract(
	const QString &key,
	const QString &text,
	TimeId sent,
	Fn<void(Extracted)> done);

} // namespace Ayu::Tasks
