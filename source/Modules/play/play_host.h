/*

Directory Opus 5
AxRT (Linux) port: sound playback through the host's audio server

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef DOPUS_PLAY_HOST_H
#define DOPUS_PLAY_HOST_H

// Start a host player for the file at volume 1 to 64 (64 is full volume, as
// SDTA_Volume); process id or -1
int play_host_start(const char *hostpath, int volume);

// Wait until the player ends; its exit status or -1
int play_host_wait(int pid);

// Ask the player to stop
void play_host_stop(int pid);

#endif
