#pragma once

#include "../../../timing/scTransportSync.h"
#include "ofxSCBuffer.h"
#include "ofxSCServer.h"
#include "ofxOscMessage.h"
#include "ofxOscBundle.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// What the tick-buffer sequencer Boxes (MetroBox, EuclideanBox,
// ArpeggiatorBox, ChordBox, MidiFile Player, HarmonyBox) share on the wire:
//
//  - sendTickAnchors: the transport anchors of a player clocked in ticks
//    (TPB per beat). Each anchor's StepAnchor, its hard flag, the counters and
//    \base's absolute tick are worked out here; the Box sends its own controls
//    (its own grouping: one batch or separate sets) from `send`, already inside
//    the anchor's timetag scope.
//  - /b_setn and /b_fill to an onset buffer: single messages, one span split
//    into messages, or a Writer packing runs into messages (each sent on its
//    own, or all of them in one bundle, as the Box chooses).
namespace scSequencer {

inline int64_t wrapTick(int64_t value, int64_t length) {
	if(length <= 0) return 0;
	const int64_t m = value % length;
	return m < 0 ? m + length : m;
}

// ── Transport anchors ───────────────────────────────────────────────────────

// One anchor, in ticks.
struct TickAnchor {
	scTransportSync::StepAnchor step;  // \anchorPos, \anchorFire
	bool hard = false;                 // \anchorHard bumped (anchorHardCounter changed)
	int64_t absTick = 0;               // the absolute tick at floor(step.pos), for \base
};

// The Box's own anchor members, by reference.
struct TickAnchorState {
	scTransportSync::Follower& follower;
	scTransportSync::StepClock& stepClock;
	bool& forceHardAnchor;
	int& anchorIdCounter;
	int& anchorHardCounter;
};

// For each anchor (from follower.poll): position, hard flag and counters, then
// send(anchor, tickAnchor) inside the anchor's timetag scope. send returns true
// when a synth was not confirmed yet (sets stored on it would go out later
// without the timetag): the next frame anchors again, hard.
template<class Send>
void sendTickAnchors(const std::vector<scTransportSync::Anchor>& anchors, double ticksPerBeat,
                     TickAnchorState s, Send send) {
	if(anchors.empty()) return;
	const int64_t period = (int64_t)std::llround(s.stepClock.getPeriod());
	for(const auto& a : anchors) {
		TickAnchor t;
		const double tickPos = a.beat * ticksPerBeat;
		t.step = s.stepClock.make(tickPos, a.discontinuity, a.playing);
		t.hard = t.step.hard || s.forceHardAnchor;
		s.forceHardAnchor = false;
		// \anchorPos is kept below the clock's period: the tick at its floor,
		// as the absolute tick nearest the transport's
		const int64_t k = (int64_t)std::floor(tickPos);
		int64_t delta = (int64_t)std::floor(t.step.pos) - wrapTick(k, period);
		if(delta > period / 2) delta -= period;
		else if(delta < -period / 2) delta += period;
		t.absTick = k + delta;
		s.anchorIdCounter = s.anchorIdCounter % (1 << 20) + 1;
		if(t.hard) s.anchorHardCounter = s.anchorHardCounter % (1 << 20) + 1;
		scTransportSync::AnchorScope scope(a);
		if(send(a, t)) { s.forceHardAnchor = true; s.follower.requestAnchor(); }
	}
}

// Calls fn(server, synth) for each server's synth (synthOf(state)) the server
// has confirmed. Returns true when one exists but is not confirmed yet.
template<class Servers, class SynthOf, class Fn>
bool forEachCreatedSynth(Servers& servers, SynthOf synthOf, Fn fn) {
	bool pending = false;
	for(auto& [server, st] : servers) {
		auto* synth = synthOf(st);
		if(!synth) continue;
		if(!synth->isCreated()) { pending = true; continue; }
		fn(server, synth);
	}
	return pending;
}

// ── Buffer writes ───────────────────────────────────────────────────────────

inline ofxOscMessage setnMessage(int bufnum, int start, const float* data, int count) {
	ofxOscMessage m;
	m.setAddress("/b_setn");
	m.addIntArg(bufnum);
	m.addIntArg(start);
	m.addIntArg(count);
	for(int i = 0; i < count; i++) m.addFloatArg(data[i]);
	return m;
}

inline ofxOscMessage fillMessage(int bufnum, int start, int count, float value) {
	ofxOscMessage m;
	m.setAddress("/b_fill");
	m.addIntArg(bufnum);
	m.addIntArg(start);
	m.addIntArg(count);
	m.addFloatArg(value);
	return m;
}

// One /b_setn, sent now.
inline void sendSetn(ofxSCBuffer* buf, int start, const float* data, int count) {
	ofxOscMessage m = setnMessage(buf->index, start, data, count);
	buf->server->sendMsg(m);
}

// One span as /b_setn messages of up to perMessage values, each sent now.
inline void sendSetnSplit(ofxSCBuffer* buf, int start, const float* data, int count, int perMessage) {
	for(int offset = 0; offset < count; offset += perMessage)
		sendSetn(buf, start + offset, data + offset, std::min(perMessage, count - offset));
}

// Runs of samples packed into /b_setn messages (up to ~2000 values each).
// SEPARATE_MESSAGES sends each message as it fills; ONE_BUNDLE sends them all
// as one OSC bundle at flush(), so a clear and the data land in the same
// server block. Messages keep the order of the calls.
class Writer {
public:
	enum Grouping { SEPARATE_MESSAGES, ONE_BUNDLE };
	Writer(ofxSCBuffer* b, Grouping g) : buf(b), grouping(g) { begin(); }
	// /b_fill with zeros
	void zero(int start, int count) {
		close();
		ofxOscMessage z = fillMessage(buf->index, start, count, 0.0f);
		add(z);
	}
	void run(int start, const float* data, int count) {
		if(values + count > 2000) close();
		m.addIntArg(start);
		m.addIntArg(count);
		for(int i = 0; i < count; i++) m.addFloatArg(data[i]);
		values += count + 2;
	}
	void flush() {
		close();
		if(bundle.getMessageCount() > 0) buf->server->sendBundle(bundle);
		bundle.clear();
	}
private:
	void begin() { m.clear(); m.setAddress("/b_setn"); m.addIntArg(buf->index); values = 0; }
	void add(ofxOscMessage& message) {
		if(grouping == ONE_BUNDLE) bundle.addMessage(message);
		else buf->server->sendMsg(message);
	}
	void close() { if(values > 0) add(m); begin(); }

	ofxSCBuffer* buf;
	Grouping grouping;
	ofxOscBundle bundle;
	ofxOscMessage m;
	int values = 0;
};

} // namespace scSequencer
