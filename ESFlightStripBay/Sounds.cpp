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
const double kLoudest = 0.45;	// of what is possible, as the radio matters more

// Hard plastic has no note of its own. Whatever it touches gives a burst of noise, dulled by these wide
// bands. Tones that fade, as of a bell, sounded like a xylophone.
struct Band
{
	double frequency, width, level;		// Hz, its Q and 1 for the loudest
};
const Band kPlastic[] = { { 900, 1.2, 0.8 }, { 2300, 1.5, 1.0 }, { 4200, 1.5, 0.7 } };

// One end of the holder goes first. Each time it is another spot of it that hits.
struct Knock
{
	double at, pitch, level, fade;		// seconds, 1 for the bands as they are, 1 for the hardest, seconds
};
const Knock kLift[kVariants][2] =
{
	{ { 0.0, 1.376, 0.5, 0.0012 }, { 0.0140, 0.975, 0.7, 0.0015 } },
	{ { 0.0, 0.919, 0.5, 0.0012 }, { 0.0130, 1.036, 0.7, 0.0015 } },
	{ { 0.0, 1.439, 0.5, 0.0012 }, { 0.0123, 0.942, 0.7, 0.0015 } },
};
const Knock kDrop[kVariants][3] =
{
	{ { 0.0, 0.907, 0.5, 0.0015 }, { 0.0098, 0.789, 1.0, 0.0028 }, { 0.0400, 1.088, 0.2, 0.0012 } },
	{ { 0.0, 1.059, 0.5, 0.0015 }, { 0.0102, 0.753, 1.0, 0.0028 }, { 0.0454, 0.982, 0.2, 0.0012 } },
	{ { 0.0, 0.953, 0.5, 0.0015 }, { 0.0122, 0.914, 1.0, 0.0028 }, { 0.0443, 0.804, 0.2, 0.0012 } },
};

// Where the noise begins. These come closest to the sounds that were chosen by ear.
const std::uint32_t kLiftNoise[kVariants] = { 269247, 47515, 110867 };
const std::uint32_t kDropNoise[kVariants] = { 174219, 372194, 118786 };

void AddKnock(std::vector<double>& wave, const Knock& knock, std::uint32_t& random)
{
	std::vector<double> burst(wave.size());
	for (std::size_t i = 0; i < burst.size(); ++i)
	{
		const double since = static_cast<double>(i) / kRate - knock.at;
		random = random * 1664525u + 1013904223u;
		const double noise = static_cast<double>(random >> 16) / 32768.0 - 1.0;
		if (since >= 0.0)
			burst[i] = noise * std::min(1.0, since / 0.00015) * std::exp(-since / knock.fade);
	}
	for (const Band& band : kPlastic)
	{
		// The usual filter of two poles, with all of its middle let through.
		const double turn = 2.0 * 3.14159265358979 * band.frequency * knock.pitch / kRate, alpha = std::sin(turn) / (2.0 * band.width);
		const double in = alpha / (1.0 + alpha), one = -2.0 * std::cos(turn) / (1.0 + alpha), two = (1.0 - alpha) / (1.0 + alpha);
		double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
		for (std::size_t i = 0; i < burst.size(); ++i)
		{
			const double y = in * (burst[i] - x2) - one * y1 - two * y2;
			x2 = x1;
			x1 = burst[i];
			y2 = y1;
			y1 = y;
			wave[i] += knock.level * band.level * y;
		}
	}
}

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
	std::vector<double> wave(static_cast<std::size_t>(kRate * (lift ? 0.05 : 0.08)));
	std::uint32_t random = (lift ? kLiftNoise : kDropNoise)[variant];
	if (lift)
		for (const Knock& knock : kLift[variant])
			AddKnock(wave, knock, random);
	else
		for (const Knock& knock : kDrop[variant])
			AddKnock(wave, knock, random);
	double most = 0.0;
	for (const double value : wave)
		most = std::max(most, std::fabs(value));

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
	const double scale = (lift ? 0.55 : 1.0) * kLoudest * 32767.0 / most;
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
