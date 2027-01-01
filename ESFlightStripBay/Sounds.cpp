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

const int kRate = 22050;
const double kLoudest = 0.35;	// of what is possible, as the radio matters more

// One tone of a knock on plastic.
struct Ring
{
	double at, frequency, fade, level;	// seconds, Hz, seconds, 1 for the loudest
};

// Something that slides, which is noise that comes and goes.
struct Slide
{
	double from, to, level;
};

const Ring kLiftRings[] = { { 0.000, 2900, 0.006, 0.5 }, { 0.000, 1700, 0.010, 0.4 } };
const Slide kLiftSlide = { 0.000, 0.110, 0.55 };

// Along the rails first, and then against the next holder, with a small bounce.
const Ring kDropRings[] = { { 0.060, 620, 0.022, 0.9 }, { 0.060, 1480, 0.014, 0.7 }, { 0.060, 3300, 0.005, 0.6 }, { 0.105, 700, 0.014, 0.3 }, { 0.105, 1650, 0.009, 0.25 } };
const Slide kDropSlide = { 0.000, 0.065, 0.35 };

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
	const Ring* const rings = lift ? kLiftRings : kDropRings;
	const std::size_t count = lift ? sizeof(kLiftRings) / sizeof(Ring) : sizeof(kDropRings) / sizeof(Ring);
	const Slide& slide = lift ? kLiftSlide : kDropSlide;
	const double pitch = 1.0 + 0.06 * (variant - 1), turn = 2.0 * 3.14159265358979;

	std::vector<double> wave(static_cast<std::size_t>(kRate * (lift ? 0.13 : 0.22)));
	std::uint32_t random = 12345u + 977u * static_cast<std::uint32_t>(variant);
	double low = 0.0, lower = 0.0, most = 0.0;
	for (std::size_t i = 0; i < wave.size(); ++i)
	{
		const double now = static_cast<double>(i) / kRate;
		random = random * 1664525u + 1013904223u;
		const double noise = static_cast<double>(random >> 16) / 32768.0 - 1.0;
		low += 0.55 * (noise - low);		// takes the hiss off
		lower += 0.12 * (low - lower);		// and this the rumble
		if (now >= slide.from && now < slide.to)
		{
			const double shape = std::sin(turn / 2.0 * (now - slide.from) / (slide.to - slide.from));
			wave[i] += slide.level * shape * shape * (low - lower);
		}
		for (std::size_t ring = 0; ring < count; ++ring)
		{
			const double since = now - rings[ring].at;
			if (since >= 0.0)
				wave[i] += rings[ring].level * std::min(1.0, since / 0.0006) * std::exp(-since / rings[ring].fade) * std::sin(turn * rings[ring].frequency * pitch * since);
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
	const double scale = (lift ? 0.5 : 1.0) * kLoudest * 32767.0 / most;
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
