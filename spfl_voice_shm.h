/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Shared lock-free voice state between PS5 native voice engine, ws2_32.dll, and spfl_hud.h */
#ifndef SPFL_VOICE_SHM_H
#define SPFL_VOICE_SHM_H

#include <stdint.h>

#define SPFL_VOICE_SHM_MAGIC 0x37325653u /* "SV27" */
#define SPFL_VOICE_UDP_PORT  27027u

typedef struct SpflVoiceShm {
    uint32_t magic;            /* SPFL_VOICE_SHM_MAGIC */
    volatile uint32_t enabled; /* 1 when Voice Chat is ON in launcher */
    volatile uint32_t peer_ipv4_be;   /* Opponent IPv4 in network byte order (written by ws2_32.dll) */
    volatile uint64_t peer_last_ms;   /* Monotonic/tick ms of last P2P game packet */
    volatile uint32_t tx_speaking;    /* 1 while local player is speaking (written by PS5 voice engine) */
    volatile uint32_t rx_speaking;    /* 1 while remote opponent is speaking (written by PS5 voice engine) */
    volatile uint32_t rx_packets;     /* Total voice packets received */
    volatile uint32_t tx_packets;     /* Total voice packets sent */
    volatile uint32_t mic_level_pct;  /* 0..100 smoothed local mic level */
    volatile uint32_t mic_muted;      /* 1 when DualSense/headset mic is hardware-muted */
    volatile uint32_t peer_voice_on;  /* 1 when remote opponent is connected on SV27 voice */
    volatile uint32_t peer_muted;     /* 1 when remote opponent's mic is muted (flags=2) */
    volatile uint32_t voice_mode;     /* 1 = All Online Matches, 2 = Friendly Rooms Only */
    volatile uint32_t room_active;    /* 1 = Voice armed/active, 0 = Standby (toggle with L1+R3) */
    volatile uint32_t soft_mute;      /* 1 = Software mic mute toggled in-game (L1+L3) */
    volatile uint32_t vol_idx;        /* 0..4 (50%..150%), live adjustable via L1+Up/Down */
    volatile uint32_t team_rgb;       /* 0x00RRGGBB active team kit color from ps5_dualsense.lua */
    volatile uint32_t match_evt_seq;  /* Monotonic match event counter */
    volatile uint32_t match_evt_type; /* 1=Kickoff, 2=Goal, 3=Whistle */
} SpflVoiceShm;

#endif /* SPFL_VOICE_SHM_H */
