#ifndef CHALLENGE_PROGRESS_H
#define CHALLENGE_PROGRESS_H
#include <stdint.h>
#define CP_CARD_COUNT 222
#define CP_SHOT_ALL 12
#define CP_VERSION 1u
#define CP_MAGIC 0x43505231u
/* Synthetic fixture construction is public for verification; never import original saves. */
typedef struct { uint32_t attempts[13], captures[13], max_bonus[13]; } cp_history;
typedef struct { cp_history game, practice; } cp_card;
typedef struct { cp_card cards[222]; uint16_t with_retries[13][5], without_retries[13][5]; } cp_ledger;
typedef struct { uint32_t magic, version; cp_ledger earned, showcase; } cp_records;
typedef enum { CP_SOURCE_RULES=0, CP_DIRECT_SHOWCASE=1 } cp_mode;
typedef enum { CP_GAME=0, CP_SPELL_PRACTICE=1 } cp_context;
typedef struct {
 cp_records *records; uint64_t sequence, active_token;
 uint32_t session_captures; uint16_t card;
 uint8_t active, spell_active, shot, difficulty, replay, retried, mode, context;
} cp_run;
void cp_records_init(cp_records *records);
int cp_records_valid(const cp_records *records);
int cp_extra_unlocked(const cp_records *records, int shot);
uint32_t cp_lastword_mask(const cp_records *records);
/* Returns 0 if unlocked, card ID 205..221 if its predicate is missing, -1 invalid. */
int cp_lastword_reason(const cp_records *records, int card);
/* Fresh, normal Boundary/Extra attempts only; Normal=1, Extra=4. */
int cp_run_begin(cp_records *, cp_run *, cp_mode, cp_context, int shot, int difficulty, int replay);
uint64_t cp_spell_begin(cp_run *, int card);
/* One successful active End returns its token; failed/duplicate/inactive End returns 0.
   Session captures update even in replay. Engine must NOT increment its own counter twice. */
uint64_t cp_spell_end(cp_run *, uint64_t token, int captured);
uint64_t cp_spell_end_bonus(cp_run *, uint64_t token, int captured, uint32_t raw_bonus);
void cp_run_retry(cp_run *);
/* Source ending only: stage 6=6A,7=6B,8=Extra. Not a game-over callback. */
int cp_source_ending(cp_run *, int stage);
void cp_run_abort(cp_run *);
#endif
