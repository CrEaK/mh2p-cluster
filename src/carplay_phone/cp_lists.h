/*
 * cp_lists - iAP2 recents and favorites for carplay_phone.so: the pure part
 * (message building, parsing, merging, Identify extension, the list file).
 * No hooks and no I/O here, so it builds and is tested on a Mac
 * (src/carplay_phone/test.sh).
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 *
 * The wire formats of StartListUpdates (0x4170) and ListUpdate (0x4171), the
 * merge rule and the test frames follow luka-dev/mib2q-carplay-rgi
 * (hook/telephony/tel_hook.c and tests/tel_hook_test.c, GPL-3.0, Copyright (c)
 * 2026 LuKa), docs/cluster-and-rgi/IAP2_COMMUNICATIONS.md there.
 */
#ifndef CP_LISTS_H
#define CP_LISTS_H

#include <stddef.h>
#include <stdint.h>

#define CP_MSG_IDENTIFY          0x1D01  /* IdentificationInformation, accessory -> phone */
#define CP_MSG_IDENT_ACCEPTED    0x1D02
#define CP_MSG_IDENT_REJECTED    0x1D03
#define CP_MSG_START_CALL_STATE  0x4154  /* StartCallStateUpdates, sent by Audi's dio_manager */
#define CP_MSG_START_COMM        0x4157  /* StartCommunicationsUpdates, sent by Audi's dio_manager */
#define CP_MSG_COMM_UPDATE       0x4158  /* CommunicationsUpdate */
#define CP_MSG_MUTE_STATUS       0x4160  /* MuteStatusUpdate, accessory -> phone */
#define CP_MSG_START_LISTS       0x4170  /* StartListUpdates */
#define CP_MSG_LIST_UPDATE       0x4171  /* ListUpdate */

#define CP_IDENT_SENT            0x0006  /* Identify: MessagesSentByAccessory */
#define CP_IDENT_RECEIVED        0x0007  /* Identify: MessagesReceivedFromDevice */

#define CP_COMM_MUTE_STATUS      9       /* 0x4157 / 0x4158 param: MuteStatus (bool) */

/* iOS capped each list at 12 on the A6 (tel12 to tel15, asked for 12); room for the 50 it gives
 * other accessories, in case it is the request that limits. */
#define CP_LIST_MAX              50
#define CP_TEXT_MAX              96      /* bytes of UTF-8, with the terminating NUL */

typedef struct {
    uint16_t index;
    char remote[CP_TEXT_MAX];   /* param 1: RemoteID, the number (or a handle) */
    char name[CP_TEXT_MAX];     /* param 2: DisplayName */
    char label[CP_TEXT_MAX];    /* param 3: Label, e.g. "mobil" */
    uint8_t service;            /* param 5: 1 phone, 2 FaceTime audio, 3 FaceTime video, 0 other */
    uint8_t type;               /* param 6: 1 incoming, 2 outgoing, 3 missed, 0 other */
    uint8_t occurrences;        /* param 9 */
    uint64_t timestamp;         /* param 7: Unix seconds */
} cp_entry_t;

/* In a parsed update: count (if sent) and the n entries in arrival order.
 * In the merged state: n is the list length and e[i]/have[i] the slot at index i. */
typedef struct {
    int count_set;
    uint16_t count;
    size_t n;
    cp_entry_t e[CP_LIST_MAX];
    uint8_t have[CP_LIST_MAX];
} cp_list_t;

typedef struct {
    cp_list_t recents;
    cp_list_t favorites;
} cp_lists_t;

/* One TLV: 2 bytes length (including these 4), 2 bytes id, value. 0 if it does not fit. */
size_t cp_put_tlv(uint8_t *out, size_t max, uint16_t id, const uint8_t *v, size_t n);

/* A control-session message: 40 40, length, msgid, params. 0 if it does not fit. */
size_t cp_build_message(uint8_t *out, size_t max, uint16_t msgid, const uint8_t *params, size_t n);

/* msgid of a control-session message starting with 40 40, else 0. */
uint16_t cp_msgid(const uint8_t *msg, size_t len);

/* StartListUpdates params: every recents and favorites property, combined recents. */
size_t cp_build_start_lists(uint8_t *out, size_t max, uint16_t recents_max, uint16_t favorites_max);

/* ListUpdate params -> out. Returns 1 if the params parsed to their end. */
int cp_parse_list_update(const uint8_t *params, size_t len, cp_lists_t *out);

/* Folds an update into the state: a count sets the length, an entry lands at its index. */
void cp_merge_lists(cp_lists_t *state, const cp_lists_t *upd);

/*
 * Identify (whole message, 40 40 ...) -> out with `sent` added to the 0x0006 list
 * and `received` to the 0x0007 list, each only where it is missing. The lists
 * are extended in place: iOS rejects a second 0x0006 or 0x0007.
 * Returns the new length; 0 (out untouched) if the message is not a well-formed
 * Identify, lacks 0x0006 or 0x0007, or does not fit. *added counts the ids added
 * (0: both were there already, the caller can send the original).
 */
size_t cp_extend_identify(const uint8_t *msg, size_t len, uint16_t sent, uint16_t received,
                          uint8_t *out, size_t max, int *added);

/* Writes the top-level TLV ids and lengths of params as "id:len id:len ..." (for the log). */
void cp_describe_params(const uint8_t *params, size_t len, char *out, size_t max);

/* The u16 message ids in the value of top-level TLV `id`, as "4154 4170 ..." (for the log). */
void cp_describe_msgid_list(const uint8_t *params, size_t len, uint16_t id, char *out, size_t max);

/*
 * The list file the Audi JAR reads (/tmp/carplay_lists), UTF-8, one line each:
 *   cplists<TAB>1<TAB><cycle>
 *   R<TAB>index<TAB>type<TAB>service<TAB>occurrences<TAB>timestamp<TAB>remote<TAB>name<TAB>label
 *   F<TAB>index<TAB>0<TAB>service<TAB>0<TAB>0<TAB>remote<TAB>name<TAB>label
 *   end<TAB><recents><TAB><favorites>
 * Only the slots received so far, in index order. Returns the length, 0 if it does not fit.
 */
size_t cp_format_lists(const cp_lists_t *l, unsigned cycle, char *out, size_t max);

/* ---- mute (tel18) --------------------------------------------------------
 * MuteStatusUpdate carries the status as param 0, one byte: iOS reads only param 0
 * and mutes the frontmost call (luka-dev/mib2q-carplay-rgi, docs/cluster-and-rgi/
 * IAP2_COMMUNICATIONS.md, read in iOS; GPL-3.0, Copyright (c) 2026 LuKa). */

/* The whole MuteStatusUpdate message. 0 if it does not fit. */
size_t cp_build_mute(uint8_t *out, size_t max, int on);

/*
 * StartCommunicationsUpdates (whole message) -> out, with the empty param `prop`
 * (a property the phone shall report) appended unless it is there. Returns the
 * new length, 0 (out untouched) if the message is not a well-formed 0x4157 or
 * does not fit. *added: 1 if the param was appended.
 */
size_t cp_extend_start_comm(const uint8_t *msg, size_t len, uint16_t prop, uint8_t *out, size_t max, int *added);

/* MuteStatus in CommunicationsUpdate params: 0 or 1, -1 if this update has none. */
int cp_comm_mute_status(const uint8_t *params, size_t len);

/*
 * The command file the Audi JAR writes (/tmp/carplay_phone_cmd), one write:
 *   cpcmd<TAB>1
 *   mute<TAB>seq<TAB>value<TAB>time
 *   end
 * seq: counts up with every command; value: 1 mute, 0 unmute, - withdrawn;
 * time: the JAR's System.currentTimeMillis() when it wrote the command.
 */
typedef struct {
    unsigned seq;
    int mute;                   /* 1, 0, or -1 withdrawn */
    unsigned long long time_ms;
} cp_command_t;

/* 1 if text is a complete, well-formed command file. */
int cp_parse_command(const char *text, size_t len, cp_command_t *out);

/*
 * The state file for the Audi JAR (/tmp/carplay_phone_state), one write:
 *   cpstate<TAB>1<TAB><cycle>
 *   mute<TAB>avail<TAB>sent_seq<TAB>sent_value<TAB>reports<TAB>reported
 *   end
 * avail: 1 once the phone accepted an Identify that announces MuteStatusUpdate;
 * sent_seq / sent_value: the last command sent this cycle (0 / -1: none);
 * reports: how many CommunicationsUpdates carried MuteStatus this cycle;
 * reported: the last of them, 0 or 1 (-1: none).
 * Returns the length, 0 if it does not fit.
 */
size_t cp_format_state(unsigned cycle, int avail, unsigned sent_seq, int sent_value, unsigned reports,
                       int reported, char *out, size_t max);

#endif
