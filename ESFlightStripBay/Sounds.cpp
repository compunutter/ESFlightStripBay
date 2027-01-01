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
// pulls the strip past the print head, a cutter snips it off and it falls into the hopper.
struct Printer
{
	double seconds, steps;			// of the motor, which makes so many steps a second
	double whirr, hiss;				// how loud the motor and the paper are
	double pause, cut, stroke;		// before the cutter, how loud it is, and the time for one way
};
const Printer kPrinter = { 1.05, 600.0, 0.13, 0.07, 0.05, 0.8, 0.055 };

const Band kMetal[] = { { 1100, 1.2, 0.8 }, { 2600, 1.5, 1.0 }, { 5200, 1.4, 0.8 } };
const Band kCase[] = { { 190, 0.9, 1.4 }, { 480, 1.0, 1.0 }, { 1400, 1.2, 0.4 } };
const Band kPaper[] = { { 1800, 0.7, 0.6 }, { 4500, 0.7, 1.0 } };

Wave NoiseFor(std::size_t length, std::uint32_t& random)
{
	Wave noise(length);
	for (double& value : noise)
		value = Noise(random);
	return noise;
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

// From nothing to 1 and back at the end.
double Fade(double at, double length, double in, double out)
{
	return std::max(0.0, std::min(1.0, std::min(at / in, (length - at) / out)));
}

void AddMotor(Wave& wave, const Printer& printer, std::uint32_t& random)
{
	const std::size_t length = static_cast<std::size_t>(printer.seconds * kRate);
	Wave steps(length), turned(length), motor(length), paper(length), gears(length);
	double phase = 0.0;
	for (std::size_t i = 0; i < length; ++i)
	{
		const double at = static_cast<double>(i) / kRate;
		const double speed = std::max(0.25, Fade(at, printer.seconds, 0.05, 0.05)) * (1.0 + 0.004 * std::sin(2.0 * kPi * 23.0 * at));
		const double before = std::floor(phase);
		phase += printer.steps * speed / kRate;
		turned[i] = phase;
		if (std::floor(phase) > before)
			steps[i] = (1.0 + 0.4 * Noise(random)) * (static_cast<int>(phase) % 2 == 0 ? 0.8 : 1.0);
	}
	AddBand(motor, steps, 420, 1.0, 1.0);
	AddBand(motor, steps, 1300, 1.0, 0.9);
	AddBand(motor, steps, 2900, 1.2, 0.5);
	AddBand(paper, NoiseFor(length, random), 3300, 0.6, 1.0);
	AddBand(gears, NoiseFor(length, random), 700, 0.8, 1.0);
	Level(motor);
	Level(paper);
	Level(gears);

	// Dark rows of text are heavier going than the space between them.
	const double row = 0.03 * kRate;
	Wave rows(static_cast<std::size_t>(length / row) + 2);
	for (double& value : rows)
		value = 0.775 + 0.225 * Noise(random);
	for (std::size_t i = 0; i < length; ++i)
	{
		const std::size_t now = static_cast<std::size_t>(i / row);
		const double text = rows[now] + (rows[now + 1] - rows[now]) * (i / row - now);
		const double teeth = 0.7 + (std::sin(2.0 * kPi * turned[i] / 24.0) < 0.0 ? -0.3 : 0.3);
		wave[i] += Fade(static_cast<double>(i) / kRate, printer.seconds, 0.012, 0.02)
			* (printer.whirr * motor[i] * std::sqrt(text) + printer.hiss * (paper[i] * text + 0.35 * gears[i] * teeth));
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
		burst[i] *= std::min(1.0, since / 0.0002) * std::exp(-since / fade);
	}
	for (const Band& band : bands)
		AddBand(hit, burst, band.frequency, band.width, band.level);
	double most = 1e-9;
	for (const double value : hit)
		most = std::max(most, std::fabs(value));
	for (std::size_t i = 0; i < length; ++i)
		wave[start + i] += level * hit[i] / most;
}

Wave MakePrinter(const Printer& printer, std::uint32_t random)
{
	const double cutter = printer.seconds + printer.pause, fall = cutter + 2.0 * printer.stroke + 0.18;
	Wave wave(static_cast<std::size_t>((fall + 0.14) * kRate));
	AddMotor(wave, printer, random);

	// The blade goes through the paper, hits its stop and comes back.
	const std::size_t start = static_cast<std::size_t>(cutter * kRate), length = static_cast<std::size_t>(2.0 * printer.stroke * kRate);
	Wave drive(length), shear(length);
	AddBand(drive, NoiseFor(length, random), 850, 1.2, 1.0);
	AddBand(shear, NoiseFor(length, random), 3800, 0.8, 1.0);
	Level(drive);
	Level(shear);
	for (std::size_t i = 0; i < length; ++i)
	{
		const double at = static_cast<double>(i) / kRate, through = (at / printer.stroke - 0.45) / 0.55;
		wave[start + i] += printer.cut * (0.10 * drive[i] * (0.6 + 0.4 * std::sin(2.0 * kPi * 130.0 * at)) * Fade(at, 2.0 * printer.stroke, 0.01, 0.01)
			+ (through > 0.0 && through < 1.0 ? 0.22 * shear[i] * through * through : 0.0));
	}
	AddHit(wave, cutter + printer.stroke, 0.006, kMetal, printer.cut, random);
	AddHit(wave, cutter + printer.stroke + 0.002, 0.016, kCase, 0.8 * printer.cut, random);
	AddHit(wave, cutter + 2.0 * printer.stroke, 0.008, kCase, 0.45 * printer.cut, random);
	AddHit(wave, fall, 0.010, kPaper, 0.22, random);
	AddHit(wave, fall + 0.035, 0.014, kPaper, 0.13, random);
	AddHit(wave, fall + 0.037, 0.010, kCase, 0.11, random);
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
		wave = MakePrinter(kPrinter, 1000u + variant);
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
