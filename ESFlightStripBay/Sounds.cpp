#include "Sounds.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

#pragma comment(lib, "winmm.lib")

namespace ESFlightStripBay
{
namespace
{

const int kRate = 44100;
const double kPi = 3.14159265358979;
const std::size_t kHeader = 44;	// of a WAV file, before the sound itself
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

typedef std::vector<double> Wave;

double Noise(std::uint32_t& random)
{
	random = random * 1664525u + 1013904223u;
	return static_cast<double>(random >> 16) / 32768.0 - 1.0;
}

// Adds what a band lets through: the usual filter of two poles, with all of its middle.
void AddBand(Wave& wave, const Wave& from, double frequency, double width, double level)
{
	const double turn = 2.0 * kPi * frequency / kRate, alpha = std::sin(turn) / (2.0 * width);
	const double in = alpha / (1.0 + alpha), one = -2.0 * std::cos(turn) / (1.0 + alpha), two = (1.0 - alpha) / (1.0 + alpha);
	double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
	for (std::size_t i = 0; i < wave.size(); ++i)
	{
		const double y = in * (from[i] - x2) - one * y1 - two * y2;
		x2 = x1;
		x1 = from[i];
		y2 = y1;
		y1 = y;
		wave[i] += level * y;
	}
}

void AddKnock(Wave& wave, const Knock& knock, std::uint32_t& random)
{
	Wave burst(wave.size());
	for (std::size_t i = 0; i < burst.size(); ++i)
	{
		const double since = static_cast<double>(i) / kRate - knock.at;
		const double noise = Noise(random);
		if (since >= 0.0)
			burst[i] = noise * std::min(1.0, since / 0.00015) * std::exp(-since / knock.fade);
	}
	for (const Band& band : kPlastic)
		AddBand(wave, burst, band.frequency * knock.pitch, band.width, knock.level * band.level);
}

// Flight strip printers burn the text into thermal paper, so there are no needles to hear. A stepper motor
// pulls the strip past the print head line by line, a cutter snips it off and it falls into the hopper.
// Only the end of the printing is here, as a whole strip takes too long when it is busy.
const double kPrinting = 0.38;		// seconds
const double kSteps = 480.0;		// of the motor in a second
const double kLine = 0.075;			// seconds for each line of text
const double kCut = kPrinting + 0.05;
const double kStroke = 0.055;		// of the cutter, one way
const double kFall = kCut + 0.32;
const double kPrinted = kFall + 0.19;

// Each step of the motor is a short knock. A smooth hum sounded like a fan.
struct Ring
{
	double frequency, fade, level;	// Hz, seconds and 1 for the loudest
};
const Ring kStep[] = { { 832, 0.0008, 0.7 }, { 2000, 0.0007, 1.0 }, { 3680, 0.0005, 0.9 } };

const Band kBlade[] = { { 1330, 0.9, 0.9 }, { 2850, 1.0, 0.6 } };
const Band kCutterCase[] = { { 179, 0.8, 1.5 }, { 414, 0.9, 1.0 }, { 1034, 1.0, 0.4 } };
const Band kHopper[] = { { 130, 0.8, 1.5 }, { 300, 0.9, 1.0 }, { 750, 1.0, 0.4 } };
const Band kPaper[] = { { 1330, 0.7, 0.8 }, { 3230, 0.7, 0.7 } };

// From 0 to 1 without a corner at either end, which would click.
double Smooth(double value)
{
	value = std::max(0.0, std::min(1.0, value));
	return value * value * (3.0 - 2.0 * value);
}

// Makes it as loud on average as any other.
void Level(Wave& wave)
{
	double power = 0.0;
	for (const double value : wave)
		power += value * value;
	const double scale = power > 0.0 ? 1.0 / std::sqrt(power / wave.size()) : 0.0;
	for (double& value : wave)
		value *= scale;
}

Wave NoiseFor(std::size_t length, std::uint32_t& random)
{
	Wave noise(length);
	for (double& value : noise)
		value = Noise(random);
	return noise;
}

// Noise in one band that goes on.
Wave Rush(std::size_t length, double frequency, double width, std::uint32_t& random)
{
	Wave rush(length);
	AddBand(rush, NoiseFor(length, random), frequency, width, 1.0);
	Level(rush);
	return rush;
}

void AddMotor(Wave& wave, std::uint32_t& random)
{
	const std::size_t length = static_cast<std::size_t>(kPrinting * kRate);
	Wave motor(length);
	double phase = 0.0;
	for (std::size_t i = 1; i < length; ++i)
	{
		const double at = static_cast<double>(i) / kRate;
		const double turn = kSteps * (0.45 + 0.55 * Smooth(std::min(at, kPrinting - at) / 0.07)) / kRate;
		const double before = std::floor(phase);
		phase += turn;
		const double step = std::floor(phase);
		if (step <= before)
			continue;

		// The step falls between two samples. Moving it to one of them would rasp.
		const double late = (phase - step) / turn / kRate;
		const double level = (static_cast<int>(step) % 2 == 0 ? 1.0 : 0.82) * (1.0 + 0.05 * Noise(random));
		for (std::size_t j = i; j < std::min(length, i + 800); ++j)
		{
			const double since = static_cast<double>(j - i) / kRate + late;
			double value = 0.0;
			for (const Ring& ring : kStep)
				value += ring.level * std::exp(-since / ring.fade) * std::sin(2.0 * kPi * ring.frequency * since);
			motor[j] += level * Smooth(since / 0.00015) * value;
		}
	}
	Level(motor);
	const Wave paper = Rush(length, 3200, 0.6, random);
	for (std::size_t i = 0; i < length; ++i)
	{
		const double at = static_cast<double>(i) / kRate, line = std::fmod(at, kLine) / kLine;
		const double text = 0.15 + 0.85 * Smooth(std::min(line, 1.0 - line) / 0.15);
		wave[i] += Smooth(std::min(at / 0.015, (kPrinting - at) / 0.03)) * (0.10 * motor[i] * text + 0.035 * paper[i] * (0.6 + 0.4 * text));
	}
}

template <std::size_t kBands>
void AddHit(Wave& wave, double at, double fade, const Band (&bands)[kBands], double level, std::uint32_t& random)
{
	const std::size_t start = static_cast<std::size_t>(at * kRate), length = std::min(wave.size() - start, static_cast<std::size_t>(fade * 12.0 * kRate));
	Wave burst = NoiseFor(length, random), hit(length);
	for (std::size_t i = 0; i < length; ++i)
	{
		const double since = static_cast<double>(i) / kRate;
		burst[i] *= Smooth(since / 0.0008) * std::exp(-since / fade);
	}
	for (const Band& band : bands)
		AddBand(hit, burst, band.frequency, band.width, band.level);
	double most = 1e-9;
	for (const double value : hit)
		most = std::max(most, std::fabs(value));
	for (std::size_t i = 0; i < length; ++i)
		wave[start + i] += level * hit[i] / most;
}

Wave MakePrinter(std::uint32_t random)
{
	Wave wave(static_cast<std::size_t>(kPrinted * kRate));
	AddMotor(wave, random);

	// The blade goes through the paper, hits its stop and comes back.
	const std::size_t start = static_cast<std::size_t>(kCut * kRate), length = static_cast<std::size_t>(2.0 * kStroke * kRate);
	const Wave drive = Rush(length, 627, 1.0, random), shear = Rush(length, 2850, 0.7, random);
	for (std::size_t i = 0; i < length; ++i)
	{
		const double at = static_cast<double>(i) / kRate;
		wave[start + i] += 0.056 * drive[i] * Smooth(std::min(at, 2.0 * kStroke - at) / 0.02)
			+ 0.08 * shear[i] * Smooth((at / kStroke - 0.45) / 0.5) * Smooth((1.05 - at / kStroke) / 0.1);
	}
	AddHit(wave, kCut + kStroke, 0.008, kBlade, 0.48, random);
	AddHit(wave, kCut + kStroke + 0.002, 0.022, kCutterCase, 0.72, random);
	AddHit(wave, kCut + 2.0 * kStroke, 0.014, kCutterCase, 0.32, random);
	AddHit(wave, kFall, 0.014, kPaper, 0.20, random);
	AddHit(wave, kFall + 0.040, 0.018, kPaper, 0.12, random);
	AddHit(wave, kFall + 0.042, 0.014, kHopper, 0.12, random);

	// Takes the edge off.
	const double follow = 1.0 - std::exp(-2.0 * kPi * 9000.0 / kRate);
	for (int pass = 0; pass < 3; ++pass)
	{
		double behind = 0.0;
		for (double& value : wave)
			value = behind += follow * (value - behind);
	}
	return wave;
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
	Wave wave;
	if (sound == Sound::Print)
		wave = MakePrinter(1000u + variant);
	else
	{
		wave.resize(static_cast<std::size_t>(kRate * (lift ? 0.05 : 0.08)));
		std::uint32_t random = (lift ? kLiftNoise : kDropNoise)[variant];
		if (lift)
			for (const Knock& knock : kLift[variant])
				AddKnock(wave, knock, random);
		else
			for (const Knock& knock : kDrop[variant])
				AddKnock(wave, knock, random);
	}
	double most = 0.0;
	for (const double value : wave)
		most = std::max(most, std::fabs(value));

	const std::uint32_t size = static_cast<std::uint32_t>(wave.size() * 2);
	std::vector<unsigned char> file;
	file.reserve(kHeader + size);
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
	StopPrinting();
}

void SoundPlayer::Play(Sound sound)
{
	m_Next = (m_Next + 1) % kVariants;
	std::vector<unsigned char>& file = m_Files[static_cast<int>(sound)][m_Next];
	if (file.empty())
		file = MakeSound(sound, m_Next);
	if (sound == Sound::Print)
		Print(file);
	else if (PlaySoundA(reinterpret_cast<LPCSTR>(file.data()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT | SND_NOSTOP))
		m_Played = true;
}

// PlaySound has one sound at a time for all of EuroScope. The printer takes so long that it would keep
// others from being heard, so it has an output of its own. What it is still busy with is not cut short.
void SoundPlayer::Print(std::vector<unsigned char>& file)
{
	if (m_Printer != nullptr && (m_Printed.dwFlags & WHDR_DONE) == 0)
		return;
	StopPrinting();
	WAVEFORMATEX format = {};
	format.wFormatTag = WAVE_FORMAT_PCM;
	format.nChannels = 1;
	format.nSamplesPerSec = kRate;
	format.nAvgBytesPerSec = kRate * 2;
	format.nBlockAlign = 2;
	format.wBitsPerSample = 16;
	if (waveOutOpen(&m_Printer, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR)
	{
		m_Printer = nullptr;
		return;
	}
	m_Printed.lpData = reinterpret_cast<LPSTR>(file.data() + kHeader);
	m_Printed.dwBufferLength = static_cast<DWORD>(file.size() - kHeader);
	if (waveOutPrepareHeader(m_Printer, &m_Printed, sizeof(m_Printed)) != MMSYSERR_NOERROR
		|| waveOutWrite(m_Printer, &m_Printed, sizeof(m_Printed)) != MMSYSERR_NOERROR)
		StopPrinting();
}

void SoundPlayer::StopPrinting()
{
	if (m_Printer == nullptr)
		return;
	waveOutReset(m_Printer);
	waveOutUnprepareHeader(m_Printer, &m_Printed, sizeof(m_Printed));
	waveOutClose(m_Printer);
	m_Printer = nullptr;
	m_Printed = {};
}

} // namespace ESFlightStripBay
