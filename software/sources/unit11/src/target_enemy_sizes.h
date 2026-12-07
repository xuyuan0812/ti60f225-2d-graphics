#ifndef TARGET_ENEMY_SIZES_H
#define TARGET_ENEMY_SIZES_H
#include <stdint.h>
/* One row per unique visible enemy-projectile canvas. Capacity covers every
 * native bullet, laser and additional stress bullet, even if all sizes differ. */
#define TARGET_ENEMY_SIZE_CAPACITY (1536u+256u+4096u)
#define TARGET_ENEMY_SIZE_HASH_BITS 13u
#define TARGET_ENEMY_SIZE_HASH (1u<<TARGET_ENEMY_SIZE_HASH_BITS)
typedef struct {uint16_t width,height;uint32_t count;} TargetEnemySizeRow;
typedef struct {
    TargetEnemySizeRow row[TARGET_ENEMY_SIZE_CAPACITY];
    uint16_t slot[TARGET_ENEMY_SIZE_HASH];
    unsigned count,total,serial,sorted,overflow,count_only;
} TargetEnemySizes;
extern TargetEnemySizes *target_enemy_size_sink;
void target_enemy_sizes_reset(TargetEnemySizes *);
void target_enemy_size_add(unsigned width,unsigned height);
void target_enemy_sizes_sort(TargetEnemySizes *);
#endif
