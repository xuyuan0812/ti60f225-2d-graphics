#include <stdlib.h>
#include <string.h>
#include "../unit11/src/target_game_sprite.h"
volatile uint32_t app_queue_selftest_stage,app_queue_selftest_result,app_queue_bad_pixel;
volatile uint64_t app_queue_cpu_fill_ticks,app_queue_gpu_fill_ticks;
volatile uint64_t app_queue_cpu_sprite_ticks,app_queue_gpu_sprite_ticks;
typedef struct {uint32_t word[16];} QueueBenchJob;
_Static_assert(sizeof(QueueBenchJob)==64,"queue descriptor layout");
static blt_result_t queue_bench_submit(QueueBenchJob *jobs,unsigned count)
{
 if(!count||count>4096||((uintptr_t)jobs&63u))return BLT_ERR_GEOMETRY;
 if(mmio_read(0,BLT_REG_STATUS)&1u)return BLT_ERR_BUSY;
 mmio_write(0,BLT_REG_STATUS,BLT_STATUS_W1C);
 mmio_write(0,BLT_REG_CMD,6);
 mmio_write(0,BLT_REG_SRC_ADDR,(uint32_t)(uintptr_t)jobs);
 mmio_write(0,BLT_REG_RECT_SIZE,UINT32_C(0x10000)|count);
 demo9_to_device();mmio_write(0,BLT_REG_CTRL,BLT_CTRL_START);
 uint64_t began=demo9_ticks();
 for(unsigned polls=0;polls<2000000u;polls++){
  uint32_t status=mmio_read(0,BLT_REG_STATUS);
  if(status&BLT_STATUS_ERROR)return BLT_ERR_HW;
  if((status&BLT_STATUS_DONE)&&!(status&BLT_STATUS_BUSY)){
   mmio_write(0,BLT_REG_STATUS,BLT_STATUS_W1C);return BLT_OK;
  }
  if(demo9_ticks()-began>=UINT64_C(200000000))return BLT_ERR_TIMEOUT;
 }
 return BLT_ERR_TIMEOUT;
}
static void queue_bench_job(QueueBenchJob *job,unsigned cmd,uint32_t source,uint32_t dest,
                           unsigned width,unsigned height,unsigned source_stride,
                           unsigned dest_stride,uint16_t color)
{
 memset(job,0,sizeof(*job));job->word[0]=UINT32_C(0x51474a31);job->word[1]=cmd;
 job->word[2]=source;job->word[3]=dest;job->word[4]=(height<<16)|width;
 job->word[5]=(source_stride<<16)|dest_stride;
 job->word[6]=UINT32_C(0xf81f0000)|color;job->word[7]=255;
}
/* This runs while scanout is disabled and before the first game clock opens.
 * It measures actual work and compares every framebuffer pixel; its timings
 * and command completions are never reported as rendered game frames. */
static __attribute__((noinline,optimize("Os"))) blt_result_t qualify_queue_renderer(void)
{
 if(!(mmio_read(0,BLT_REG_CAPS)&32u))return BLT_OK;
 app_queue_selftest_stage=1;
 if(!target_game_memory_ready())return BLT_ERR_HW;
 void *allocation=malloc(400u*sizeof(QueueBenchJob)+63u);
 if(!allocation)return BLT_ERR_HW;
 QueueBenchJob *jobs=(QueueBenchJob *)(void*)(((uintptr_t)allocation+63u)&~(uintptr_t)63u);
 blt_demo_cpu_backend_t cpu={0};blt_demo_backend_t backend;
 blt_demo_cpu_region_t regions[2]={{DEMO9_FRAME_A,(blt_pixel_t *)(uintptr_t)DEMO9_FRAME_A,640u*480u},
                                 {DEMO9_FRAME_B,(blt_pixel_t *)(uintptr_t)DEMO9_FRAME_B,640u*480u}};
 blt_result_t rc=blt_demo_cpu_backend_init(&cpu,regions,2,&backend);
 if(rc!=BLT_OK)return rc;
 uint64_t began=demo9_ticks();
 rc=blt_cpu_fill((blt_pixel_t *)(uintptr_t)DEMO9_FRAME_A,640,0,0,640,480,0x0841);
 app_queue_cpu_fill_ticks=demo9_ticks()-began;if(rc!=BLT_OK)return rc;
 queue_bench_job(jobs,1,0,DEMO9_FRAME_B,640,480,0,640,0x0841);
 began=demo9_ticks();rc=queue_bench_submit(jobs,1);
 app_queue_gpu_fill_ticks=demo9_ticks()-began;if(rc!=BLT_OK)return rc;
 app_queue_selftest_stage=2;demo9_from_device();
 for(unsigned i=0;i<640u*480u;i++)if(PIXEL(DEMO9_FRAME_A+2u*i)!=0x0841||PIXEL(DEMO9_FRAME_B+2u*i)!=0x0841){app_queue_bad_pixel=i+1;return BLT_ERR_HW;}
 const target_game_sprite_t *art=&target_bullet_needle_art;
 if(!art->width||art->width>=384||!art->height||art->height>=448)return BLT_ERR_HW;
 for(unsigned k=0;k<400;k++){
  unsigned left=(k*37u)%(384u-art->width),top=(k*17u)%(448u-art->height);
  queue_bench_job(jobs+k,3,(uint32_t)(uintptr_t)art->pixels,
     DEMO9_FRAME_B+2u*((top+16u)*640u+left+128u),art->width,art->height,art->width,640,0);
 }
 began=demo9_ticks();
 for(unsigned k=0;k<400;k++){
  unsigned left=(k*37u)%(384u-art->width),top=(k*17u)%(448u-art->height);
  rc=target_game_sprite(&backend,DEMO9_FRAME_A,art,(float)(left+art->pivot_x),(float)(top+art->pivot_y));
  if(rc!=BLT_OK)return rc;
 }
 app_queue_cpu_sprite_ticks=demo9_ticks()-began;
 began=demo9_ticks();rc=queue_bench_submit(jobs,400);
 app_queue_gpu_sprite_ticks=demo9_ticks()-began;if(rc!=BLT_OK)return rc;
 app_queue_selftest_stage=3;demo9_from_device();
 for(unsigned i=0;i<640u*480u;i++)if(PIXEL(DEMO9_FRAME_A+2u*i)!=PIXEL(DEMO9_FRAME_B+2u*i)){app_queue_bad_pixel=i+1;return BLT_ERR_HW;}
 if(guard_a!=region_hash(DEMO9_FRAME_A-64u,true)||guard_b!=region_hash(DEMO9_FRAME_B-64u,true))return BLT_ERR_HW;
 free(allocation);app_queue_selftest_stage=4;app_queue_selftest_result=1;return BLT_OK;
}
