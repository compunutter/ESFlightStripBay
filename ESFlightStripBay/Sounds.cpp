#include "Sounds.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

#pragma comment(lib, "winmm.lib")

namespace ESFlightStripBay
{
namespace
{

const int kRate = 44100;
const double kLoudest = 0.35;	// of what is possible, as the radio matters more

// What a thin holder of hard plastic rings with, for a few thousandths of a second. The tones do not go
// together, or it would sound like a bell.
struct Tone
{
	double frequency, fade, level;	// Hz, seconds, 1 for the loudest
};
const Tone kPlastic[] = { { 540, 0.011, 0.45 }, { 1230, 0.009, 0.9 }, { 2070, 0.007, 1.0 }, { 3390, 0.005, 0.8 }, { 4870, 0.0035, 0.6 }, { 6650, 0.002, 0.4 } };

// A strip never comes down flat: one end hits first, then the other, and then it rattles.
struct Knock
{
	double at, pitch, level;		// seconds, 1 for the tones as they are, 1 for the hardest
};
const Knock kLift[] = { { 0.000, 1.25, 0.6 }, { 0.016, 1.42, 1.0 }, { 0.041, 1.33, 0.25 } };
const Knock kDrop[] = { { 0.000, 1.12, 0.55 }, { 0.021, 0.94, 1.0 }, { 0.052, 1.06, 0.4 }, { 0.071, 1.17, 0.2 }, { 0.084, 1.21, 0.1 } };

void Put(std::vector<unsigned char>& file, std::uint32_t value, int bytes)
{
	for (int i = 0; i < bytes; ++i)
		file.push_back(static_cast<unsigned char>(value >> (8 * i)));
}

void Put(std::vector<unsigned char>& file, const char* text)
{
	for (; *text != 0; ++text)
		file.push_back(static_cast<unsigned char>(*text));
}

} // namespace

std::vector<unsigned char> MakeSound(Sound sound, int variant)
{
	const bool lift = sound == Sound::Lift;
	const Knock* const knocks = lift ? kLift : kDrop;
	const std::size_t count = lift ? sizeof(kLift) / sizeof(Knock) : sizeof(kDrop) / sizeof(Knock);
	const double pitch = 1.0 + 0.05 * (variant - 1), spread = 1.0 + 0.15 * (variant - 1), turn = 2.0 * 3.14159265358979;

	std::vector<double> wave(static_cast<std::size_t>(kRate * (lift ? 0.10 : 0.16)));
	std::uint32_t random = 12345u + 977u * static_cast<std::uint32_t>(variant);
	double most = 0.0;
	for (std::size_t i = 0; i < wave.size(); ++i)
	{
		const double now = static_cast<double>(i) / kRate;
		random = random * 1664525u + 1013904223u;
		const double noise = static_cast<double>(random >> 16) / 32768.0 - 1.0;
		for (std::size_t knock = 0; knock < count; ++knock)
		{
			const double since = now - knocks[knock].at * spread;
			if (since < 0.0)
				continue;
			double value = 0.9 * noise * std::exp(-since / 0.0008);		// the click of the edges
			for (const Tone& tone : kPlastic)
				value += tone.level * std::exp(-since / tone.fade) * std::sin(turn * tone.frequency * pitch * knocks[knock].pitch * since);
			wave[i] += knocks[knock].level * value;
		}
		most = std::max(most, std::fabs(wave[i]));
	}

	const std::uint32_t size = static_cast<std::uint32_t>(wave.size() * 2);
	std::vector<unsigned char> file;
	file.reserve(44 + size);
	Put(file, "RIFF");
	Put(file, 36 + size, 4);
	Put(file, "WAVEfmt ");
	Put(file, 16, 4);
	Put(file, 1, 2);			// PCM
	Put(file, 1, 2);			// mono
	Put(file, kRate, 4);
	Put(file, kRate * 2, 4);
	Put(file, 2, 2);
	Put(file, 16, 2);
	Put(file, "data");
	Put(file, size, 4);
	const double scale = (lift ? 0.6 : 1.0) * kLoudest * 32767.0 / most;
	for (const double value : wave)
		Put(file, static_cast<std::uint32_t>(static_cast<std::int32_t>(std::lround(value * scale))), 2);
	return file;
}

// What is still being played is about to go away with the DLL.
SoundPlayer::~SoundPlayer()
{
	if (m_Played)
		PlaySoundA(nullptr, nullptr, 0);
}

void SoundPlayer::Play(Sound sound)
{
	m_Next = (m_Next + 1) % kVariants;
	std::vector<unsigned char>& file = m_Files[static_cast<int>(sound)][m_Next];
	if (file.empty())
		file = MakeSound(sound, m_Next);
	if (PlaySoundA(reinterpret_cast<LPCSTR>(file.data()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT | SND_NOSTOP))
		m_Played = true;
}

} // namespace ESFlightStripBay
