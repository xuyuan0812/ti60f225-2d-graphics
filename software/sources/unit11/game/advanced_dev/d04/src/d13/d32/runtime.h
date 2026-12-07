#ifndef REFERENCE_STAGE_RUNTIME_H
#define REFERENCE_STAGE_RUNTIME_H
#include <stdint.h>
#include <stddef.h>
#define RS_LANES 2u
#define RS_ENEMIES 64u
#define RS_BOSSES 4u
#define RS_EDGES 8u
#define RS_EVENT_SLOTS 4u
#define RS_EVENTS_PER_LANE 256u
#define RS_DISPATCH_BUDGET 256u
#define RS_Q 256
/* Standalone foundation contract, not an original-engine compatibility ABI. */
typedef uint32_t rs_handle; /* monotonically allocated; zero is null */
typedef enum { RS_OK, RS_BAD_PROGRAM, RS_BAD_HANDLE, RS_OVERFLOW, RS_BUDGET, RS_UNIMPLEMENTED } rs_error;
typedef enum { RS_SPAWN, RS_WAIT_BOSS_EMPTY, RS_WAIT_EDGE, RS_EMIT_EDGE,
 RS_WAIT_SIGNAL, RS_SET_SIGNAL, RS_WAIT_MESSAGE, RS_WAIT_EVENT, RS_PUBLISH_EVENT, RS_CONTROL, RS_END } rs_op;
typedef enum { RS_DEATH, RS_RETREAT, RS_SCRIPT_END, RS_MASTER_REMOVED } rs_removal;
typedef enum { RS_TRACE_SPAWN, RS_TRACE_SKIP, RS_TRACE_REMOVE, RS_TRACE_REGISTER,
 RS_TRACE_UNREGISTER, RS_TRACE_EDGE, RS_TRACE_SIGNAL, RS_TRACE_POOL_DROP } rs_trace_kind;
typedef struct { int32_t x,y,vx,vy; uint16_t behavior,hp; int16_t item; uint32_t score; uint8_t mirrored,linked; rs_handle master; } rs_spawn;
typedef struct {
 uint32_t tick; rs_op op; uint8_t difficulty_mask, skip_if_boss_present, skip_if_suppressed;
 uint8_t argument, drop_if_full; uint32_t value; rs_spawn spawn;
} rs_event;
typedef struct { rs_handle id,master; uint32_t local_tick; int32_t x,y,vx,vy;
 uint16_t behavior,hp; int16_t item; uint32_t score; uint8_t active,linked,mirrored; } rs_enemy;
typedef struct { const rs_event *events; size_t count,pc; uint32_t tick; uint8_t ended,blocked; } rs_lane;
typedef struct { rs_trace_kind kind; uint32_t wall_tick,lane_tick; rs_handle entity;
 uint16_t behavior; uint8_t lane,detail; } rs_trace;
struct rs_state;
typedef void (*rs_trace_fn)(void *,const rs_trace *);
/* Init hook may register boss slots; must not mutate program or call rs_step. */
typedef void (*rs_spawn_fn)(struct rs_state *,rs_handle,void *);
/* Return 1=handled, 0=block/retry, -1=unsupported. */
typedef int (*rs_control_fn)(struct rs_state *,const rs_event *,void *);
typedef struct rs_state {
 rs_lane lanes[RS_LANES]; rs_enemy enemies[RS_ENEMIES]; rs_handle bosses[RS_BOSSES];
 int32_t event_slots[RS_EVENT_SLOTS];
 uint32_t edge[RS_EDGES],signal,wall_tick,next_id,spawned,skipped,pool_dropped,removed[4];
 uint8_t difficulty_bit,paused,message_busy,boss_present,suppress_spawns;
 rs_error error; rs_trace_fn trace; rs_spawn_fn on_spawn; rs_control_fn control; void *context;
} rs_state;
/* Programs must remain immutable/live. Nondecreasing ticks, terminal END,
   <=256 records/lane. Zero-length lane allowed. Init failure leaves state alone. */
int rs_init(rs_state *,const rs_event *a,size_t na,const rs_event *b,size_t nb,uint8_t difficulty_bit);
void rs_step(rs_state *); /* timeline0 then1, then all enemy clocks/motion */
rs_enemy *rs_find(rs_state *,rs_handle);
rs_handle rs_create(rs_state *,const rs_spawn *); /* 0=full/error, never overwrites */
int rs_remove(rs_state *,rs_handle,rs_removal);
int rs_register_boss(rs_state *,unsigned,rs_handle);
int rs_unregister_boss(rs_state *,unsigned,rs_handle); /* expected identity mandatory */
int rs_publish_event(rs_state *,int32_t); /* fills every free slot; returns number filled */
int rs_emit_edge(rs_state *,unsigned); /* monotonically counted, no dropping */
int rs_set_velocity(rs_state *,rs_handle,int32_t,int32_t);
unsigned rs_active(const rs_state *);
#endif
