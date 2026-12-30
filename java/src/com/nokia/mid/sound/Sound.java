package com.nokia.mid.sound;

import java.io.*;
import javax.microedition.media.*;
import javax.microedition.media.control.VolumeControl;

public class Sound {
    public static final int FORMAT_TONE = 1, FORMAT_WAV = 5;
    public static final int SOUND_PLAYING = 0, SOUND_STOPPED = 1, SOUND_UNINITIALIZED = 3;
    private Player player;
    private SoundListener listener;
    private int gain = 255;

    public Sound(byte[] data, int type) { init(data, type); }
    public Sound(int freq, long duration) { init(freq, duration); }
    public static int getConcurrentSoundCount(int type) { return 1; }
    public static int[] getSupportedFormats() { return new int[]{FORMAT_WAV}; }
    public int getGain() { return gain; }
    public int getState() {
        return player == null ? SOUND_UNINITIALIZED :
            player.getState() == Player.STARTED ? SOUND_PLAYING : SOUND_STOPPED;
    }
    private void attach(Player p) {
        player = p;
        setGain(gain);
        p.addPlayerListener((source, event, data) -> {
            if (listener != null) listener.soundStateChanged(this, getState());
        });
    }
    public void init(byte[] data, int type) {
        release();
        if (type != FORMAT_WAV) return;
        try { attach(Manager.createPlayer(new ByteArrayInputStream(data), "audio/x-wav")); }
        catch (IOException | MediaException badAudio) { throw new IllegalArgumentException(badAudio); }
    }
    public void init(int freq, long duration) { release(); attach(Manager.frequency(freq, duration)); }
    public void play(int loop) {
        if (player == null) return;
        player.stop();
        player.setLoopCount(loop == 0 ? -1 : loop);
        player.start();
    }
    public void release() {
        Player old = player;
        player = null;
        if (old != null) old.close();
    }
    public void resume() { if (player != null) player.start(); }
    public void setGain(int value) {
        gain = Math.max(0, Math.min(255, value));
        if (player != null) ((VolumeControl)player.getControl("VolumeControl")).setLevel(gain * 100 / 255);
    }
    public void setSoundListener(SoundListener l) { listener = l; }
    public void stop() { if (player != null) player.stop(); }
}
