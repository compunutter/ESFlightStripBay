#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>

#include <vector>

namespace ESFlightStripBay
{

// A strip in its plastic holder that is taken out of the bay, one that is put into it, and the printer
// with a new one.
enum class Sound { Lift, Drop, Print };

const int kVariants = 3;	// of each, so that it does not sound like a machine

// A whole WAV file, worked out here so that there are no recordings to install.
std::vector<unsigned char> MakeSound(Sound sound, int variant);

class SoundPlayer
{
public:
	SoundPlayer() = default;
	~SoundPlayer();
	SoundPlayer(const SoundPlayer&) = delete;
	SoundPlayer& operator=(const SoundPlayer&) = delete;

	// Returns at once. One of EuroScope's own sounds is not interrupted, so there may be none.
	void Play(Sound sound);

private:
	void Print(std::vector<unsigned char>& file);
	void StopPrinting();

	std::vector<unsigned char> m_Files[3][kVariants];	// Windows plays from here, so they stay
	int m_Next = 0;
	bool m_Played = false;
	HWAVEOUT m_Printer = nullptr;
	WAVEHDR m_Printed = {};
};

} // namespace ESFlightStripBay
