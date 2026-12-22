/*
	PSSwanStation - the sound: the emulator's 44.1 kHz to the output's 48.

	SPDX-FileCopyrightText: 2026 Press5elect
	SPDX-License-Identifier: GPL-3.0-or-later

	The emulator runs at the display's pace and the output port at its own
	48 kHz clock, and the two drift apart. push() resamples (resample.h) into a
	ring the output thread drains, at a ratio nudged by at most 0.5 %,
	inaudibly, to keep 60 ms in it (or 32 or 16: "Sound delay") (dynamic rate control, as
	RetroArch and PSFlyCast do). When the game keeps its own exact speed (the
	pacing setting) the nudging is a fifth of that, only against the two
	clocks' slow drift. The nudge follows the ring's level over half a second:
	it goes up and down with every frame and grain, and the pitch would with it.
	A ring filled far over its target (frames given in a burst) goes on from
	the newest sound, instead of staying late or holding the emulator; a dry
	one plays silence, and one that runs dry again and again, for a moment
	each time, is kept fuller for a while.

	Where the game's sound breaks off, to silence or to another place in it,
	it is not cut: what was last heard goes on for 4 ms, turned round at its
	last sample so that it leaves in the direction it was going, and fades
	while what follows fades in.

	The interface's own sounds (sound.cpp) are 48 kHz already: they are mixed
	into what goes out, game or no game. So is the menus' music, one piece
	played round and round, which comes and goes with a fade. A video's sound
	(an ES-DE theme's, video.cpp) comes at its own rate and channels: it is
	made 48 kHz stereo into a ring of its own, and the music is lowered while
	it plays.
*/
#include "fe.h"
#include "resample.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <memory>
#include <mutex>
#include <vector>

namespace fe::audio
{
namespace
{
constexpr double InRate = 44100.0, OutRate = 48000.0;
constexpr size_t Capacity = 9600;		// frames: 200 ms
// How much is kept ahead of the output (Settings, Audio, "Audio Latency"):
// 60, 32 or 16 ms. Less is heard sooner, and runs dry sooner when a frame of
// the game comes late.
const size_t Targets[3] = { 2880, 1536, 768 };
size_t Target = Targets[0];				// with `extra`
// Kept ahead on top while the game's frames keep coming late.
size_t chosen = Targets[0], extra;
constexpr size_t MostKept = 4608;		// frames: 96 ms, whatever was chosen
constexpr double MaxRateDelta = 0.005;

std::mutex mutex;
std::vector<int16_t> ring(Capacity * 2);
size_t readPos, writePos, filled;
double phase;
double nudge;							// -1..1, the ring's level against the target, smoothed
Resampler game(44100, 48000);
std::atomic<bool> isPaused{true};
std::atomic<int> volume{100};
std::atomic<unsigned> dry{0};
bool primed;

// The sound that was heard last and how it goes over into what follows.
constexpr size_t Joint = 192;			// frames: 4 ms
int16_t heard[(Joint + 1) * 2];			// a ring; heardAt is the oldest
size_t heardAt;
float leaving[Joint * 2];
size_t joining = Joint;					// how far it is; Joint: done
bool sounding;							// the last frame came from the game
bool jumped;							// the ring's sound does not follow on what was heard

// How long ago it last ran dry, and for how long it was silent then.
constexpr uint64_t Second = 48000;
uint64_t sinceDry = ~0ull / 2, silentFor;
bool ranDry;
bool open;

// The interface's sounds being played.
struct Voice
{
	std::shared_ptr<const std::vector<int16_t>> frames;	// stereo
	size_t at = 0;
	int fading = -1;		// frames of a fade-out left, or -1
	int gain = 100;			// percent, under the volume
};
constexpr int FadeFrames = 1920;		// 40 ms
std::vector<Voice> voices;

// The menus' music: what plays, and what should.
std::shared_ptr<const std::vector<int16_t>> musicNow, musicWanted;
size_t musicAt;
float musicGain;						// 0..1, moving towards 1 or 0
std::atomic<int> musicVolume{60};
std::atomic<unsigned> musicLaps{0};
std::atomic<bool> muted{false};
constexpr float MusicFade = 1.f / (48000.f * 1.2f);		// per frame: 1.2 s from silence to full

// A video's sound: 48 kHz stereo, a second at most, and how it was resampled.
constexpr size_t StreamCapacity = 48000;
std::vector<int16_t> stream(StreamCapacity * 2);
size_t streamRead, streamWrite, streamFilled;
double streamPhase;
Resampler video(44100, 48000);
std::atomic<int> streamVolume{100};
float musicDuck = 1.f;					// the music's part while a video speaks

// With the lock held.
void mixMusic(int16_t *out, size_t frames)
{
	if (!musicNow && !musicWanted)
		return;
	// Down to a quarter while a video's sound plays, back up after it.
	const float duckTarget = streamFilled > 0 ? 0.25f : 1.f;
	const float level = (float)volume * (float)musicVolume / 10000.f;
	for (size_t i = 0; i < frames; i++)
	{
		musicDuck += (duckTarget - musicDuck) * 0.0002f;
		if (musicNow != musicWanted)
		{
			// The piece changes, or ends: this one goes out first.
			musicGain -= MusicFade * 2.f;
			if (musicGain <= 0 || !musicNow)
			{
				musicNow = musicWanted;
				musicAt = 0;
				musicGain = 0;
			}
		}
		else if (musicGain < 1.f)
			musicGain = std::min(musicGain + MusicFade, 1.f);
		if (!musicNow)
			return;
		const std::vector<int16_t>& data = *musicNow;
		const size_t total = data.size() / 2;
		if (total == 0)
			return;
		const float gain = musicGain * level * musicDuck;
		out[i * 2] = (int16_t)std::clamp((int)(out[i * 2] + data[musicAt * 2] * gain), -32768, 32767);
		out[i * 2 + 1] = (int16_t)std::clamp((int)(out[i * 2 + 1] + data[musicAt * 2 + 1] * gain), -32768, 32767);
		if (++musicAt >= total)
		{
			// Round again: a playlist (sound.cpp) moves to its next piece now.
			musicAt = 0;
			musicLaps++;
		}
	}
}

// With the lock held.
void mixStream(int16_t *out, size_t frames)
{
	if (streamFilled == 0)
		return;
	const int gain = volume * streamVolume / 100;
	const size_t n = std::min(frames, streamFilled);
	for (size_t i = 0; i < n; i++)
	{
		const int l = stream[streamRead * 2] * gain / 100, r = stream[streamRead * 2 + 1] * gain / 100;
		out[i * 2] = (int16_t)std::clamp(out[i * 2] + l, -32768, 32767);
		out[i * 2 + 1] = (int16_t)std::clamp(out[i * 2 + 1] + r, -32768, 32767);
		streamRead = (streamRead + 1) % StreamCapacity;
	}
	streamFilled -= n;
}

// With the lock held.
void mixVoices(int16_t *out, size_t frames)
{
	if (voices.empty())
		return;
	for (Voice& voice : voices)
	{
		const int gain = volume * voice.gain / 100;
		const std::vector<int16_t>& data = *voice.frames;
		const size_t total = data.size() / 2;
		for (size_t i = 0; i < frames && voice.at < total; i++, voice.at++)
		{
			int l = data[voice.at * 2] * gain / 100, r = data[voice.at * 2 + 1] * gain / 100;
			if (voice.fading >= 0)
			{
				l = l * voice.fading / FadeFrames;
				r = r * voice.fading / FadeFrames;
				if (voice.fading > 0)
					voice.fading--;
			}
			out[i * 2] = (int16_t)std::clamp(out[i * 2] + l, -32768, 32767);
			out[i * 2 + 1] = (int16_t)std::clamp(out[i * 2 + 1] + r, -32768, 32767);
		}
		if (voice.fading == 0)
			voice.at = total;
	}
	voices.erase(std::remove_if(voices.begin(), voices.end(),
			[](const Voice& voice) { return voice.at >= voice.frames->size() / 2; }), voices.end());
}
}

void init()
{
	clear();
	open = platform::audioOpen();
	diag::mark("audio: output %s", open ? "open" : "not available");
}

void shutdown()
{
	if (open)
		platform::audioClose();
	open = false;
}

void clear()
{
	std::lock_guard<std::mutex> lock(mutex);
	readPos = writePos = filled = 0;
	phase = 0;
	nudge = 0;
	game.reset();
	primed = false;
	ranDry = false;
	jumped = true;
}

void setPaused(bool paused)
{
	isPaused = paused;
}

void setVolume(int percent)
{
	volume = std::clamp(percent, 0, 100);
}

float fill()
{
	std::lock_guard<std::mutex> lock(mutex);
	return (float)filled / Capacity;
}

unsigned underruns()
{
	return dry;
}

void push(const int16_t *samples, size_t frames)
{
	if (muted)
		return;
	std::lock_guard<std::mutex> lock(mutex);
	const size_t wanted = Targets[std::clamp(options::frontend().audioLatency, 0, 2)];
	if (wanted != chosen)
	{
		chosen = wanted;
		extra = 0;
	}
	Target = chosen + extra;
	// What the game's timing and the nudge make of it stays under twice the
	// target and a few frames; more would take the nudge minutes to undo.
	if (primed && filled > std::min(Target * 2 + 2400, Capacity - 1024))
	{
		readPos = (readPos + filled - Target) % Capacity;
		filled = Target;
		nudge = 0;
		jumped = true;
	}
	double deviation = ((double)filled - (double)Target) / (double)Target;
	deviation = std::clamp(deviation, -1.0, 1.0);
	if (options::frontend().pacing != 0)
		deviation *= 0.2;
	nudge += (deviation - nudge) * std::min((double)frames / (InRate * 0.5), 1.0);
	// More than the target in the ring: consume the input a little faster.
	const double step = InRate / OutRate * (1.0 + MaxRateDelta * nudge);
	for (size_t i = 0; i < frames; i++)
	{
		game.push(samples[i * 2], samples[i * 2 + 1]);
		while (phase < 1.0)
		{
			if (filled >= Capacity)
				break;		// running fast: this output frame is dropped
			game.at(phase, ring[writePos * 2], ring[writePos * 2 + 1]);
			writePos = (writePos + 1) % Capacity;
			filled++;
			phase += step;
		}
		if (phase >= 1.0)
			phase -= 1.0;
		else
			phase = 0;
	}
}

void playSound(std::shared_ptr<const std::vector<int16_t>> frames, int gain)
{
	if (!frames || frames->size() < 2 || gain <= 0)
		return;
	std::lock_guard<std::mutex> lock(mutex);
	if (voices.size() >= 12)
		return;
	Voice voice;
	voice.frames = std::move(frames);
	voice.gain = std::clamp(gain, 0, 200);
	voices.push_back(std::move(voice));
}

void setMusic(std::shared_ptr<const std::vector<int16_t>> frames)
{
	std::lock_guard<std::mutex> lock(mutex);
	musicWanted = std::move(frames);
}

void pushStream(const int16_t *samples, size_t frames, int channels, int rate)
{
	if (samples == nullptr || frames == 0 || channels <= 0 || rate <= 0)
		return;
	std::lock_guard<std::mutex> lock(mutex);
	const double step = (double)rate / OutRate;
	video.setRates(rate, (int)OutRate);
	for (size_t f = 0; f < frames; f++)
	{
		// Mono to both sides; more than two channels: the front two.
		const int16_t l = samples[f * channels];
		const int16_t r = channels > 1 ? samples[f * channels + 1] : l;
		video.push(l, r);
		while (streamPhase < 1.0)
		{
			if (streamFilled >= StreamCapacity)
				break;		// more than a second ahead: dropped
			video.at(streamPhase, stream[streamWrite * 2], stream[streamWrite * 2 + 1]);
			streamWrite = (streamWrite + 1) % StreamCapacity;
			streamFilled++;
			streamPhase += step;
		}
		streamPhase = streamPhase >= 1.0 ? streamPhase - 1.0 : 0;
	}
}

void clearStream()
{
	std::lock_guard<std::mutex> lock(mutex);
	streamRead = streamWrite = streamFilled = 0;
	streamPhase = 0;
	video.reset();
}

void setStreamVolume(int percent)
{
	streamVolume = std::clamp(percent, 0, 100);
}

void setMusicVolume(int percent)
{
	musicVolume = std::clamp(percent, 0, 100);
}

unsigned musicRounds()
{
	return musicLaps;
}

void setMuted(bool mute)
{
	if (muted.exchange(mute) != mute)
		clear();
}

void stopSounds()
{
	std::lock_guard<std::mutex> lock(mutex);
	for (Voice& voice : voices)
		if (voice.fading < 0)
			voice.fading = FadeFrames;
}

namespace
{
// The sound breaks here: what was heard last, turned round, is what leaves.
void breakOff()
{
	const size_t last = (heardAt + Joint) % (Joint + 1);
	for (int side = 0; side < 2; side++)
		for (size_t i = 0; i < Joint; i++)
			leaving[i * 2 + side] = 2.f * heard[last * 2 + side]
					- heard[((last + Joint - i) % (Joint + 1)) * 2 + side];
	joining = 0;
}

// One frame of the game's part goes out.
void give(int16_t *out, int16_t l, int16_t r)
{
	int16_t frame[2] = { l, r };
	if (joining < Joint)
	{
		// What leaves is gone after half of it: turned round, it can go over
		// what was there by far.
		const float x = (float)(joining + 1) / (float)(Joint + 1), y = std::min(x * 2.f, 1.f);
		const float part = x * x * (3.f - 2.f * x), rest = 1.f - y * y * (3.f - 2.f * y);
		for (int side = 0; side < 2; side++)
			frame[side] = (int16_t)std::clamp(frame[side] * part + leaving[joining * 2 + side] * rest, -32768.f,
					32767.f);
		joining++;
	}
	heard[heardAt * 2] = frame[0];
	heard[heardAt * 2 + 1] = frame[1];
	heardAt = (heardAt + 1) % (Joint + 1);
	const int gain = volume;
	out[0] = (int16_t)(frame[0] * gain / 100);
	out[1] = (int16_t)(frame[1] * gain / 100);
}

void giveSilence(int16_t *out, size_t frames)
{
	if (frames > 0 && sounding)
		breakOff();
	sounding = false;
	for (size_t i = 0; i < frames; i++)
		give(out + i * 2, 0, 0);
}

// The sound goes on after it ran dry. A short gap a minute or less after
// another: the game's frames come late again and again, so more is kept.
// Not for one long stall, which no ring would have covered.
void afterDry()
{
	if (!ranDry)
		return;
	ranDry = false;
	if (silentFor > Target * 2 + 2400)
		return;
	if (sinceDry < 60 * Second)
		extra = std::min({ extra + chosen / 4, chosen, MostKept - chosen });
	sinceDry = 0;
}

// The game's part of a grain, with the lock held.
void renderGame(int16_t *out, size_t frames)
{
	// After a start or an underrun, wait for the ring to reach its target
	// once, so the output does not chase an empty ring grain by grain.
	if (!isPaused && !primed && filled >= chosen + extra)
	{
		primed = true;
		afterDry();
	}
	if (isPaused || !primed)
	{
		if (!isPaused)
			silentFor += frames;
		giveSilence(out, frames);
		return;
	}
	const size_t available = std::min(filled, frames);
	if (available > 0 && (jumped || !sounding))
	{
		breakOff();
		jumped = false;
		sounding = true;
	}
	for (size_t i = 0; i < available; i++)
	{
		give(out + i * 2, ring[readPos * 2], ring[readPos * 2 + 1]);
		readPos = (readPos + 1) % Capacity;
	}
	filled -= available;
	sinceDry += available;
	// Even for five minutes: a little less is kept, and again a minute later.
	if (extra > 0 && sinceDry >= 300 * Second)
	{
		extra -= std::min(extra, chosen / 8);
		sinceDry -= 60 * Second;
	}
	if (available < frames)
	{
		giveSilence(out + available * 2, frames - available);
		dry++;
		primed = false;
		ranDry = true;
		silentFor = frames - available;
	}
}
}

void render(int16_t *out, size_t frames)
{
	std::lock_guard<std::mutex> lock(mutex);
	renderGame(out, frames);
	mixMusic(out, frames);
	mixStream(out, frames);
	mixVoices(out, frames);
}

}
