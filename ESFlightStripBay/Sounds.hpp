#pragma once

#include <vector>

namespace ESFlightStripBay
{

// A strip in its plastic holder that is taken out of the bay, and one that is put into it.
enum class Sound { Lift, Drop };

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
	std::vector<unsigned char> m_Files[2][kVariants];	// Windows plays from here, so they stay
	int m_Next = 0;
	bool m_Played = false;
};

} // namespace ESFlightStripBay
