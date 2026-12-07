#ifndef TARGET_HUD_INTEGER_H
#define TARGET_HUD_INTEGER_H
#include <stddef.h>
#include <limits.h>
/* Exact ABI of the HUD integer arguments, not a printf replacement. */
_Static_assert(UINT_MAX == 4294967295u && INT_MAX == 2147483647 &&
               INT_MIN == (-2147483647 - 1), "HUD requires 32-bit int/unsigned");
/* Public wrappers below return required bytes excluding NUL. With cap>0, dst
 * must designate cap writable bytes; cap==0 permits NULL and writes nothing.
 * No source string is supplied by callers: all prefixes are private literals.
 * Prefixes used here are at most nine bytes; with sign and 32-bit magnitude
 * the output is at most 20 bytes, so used cannot wrap. */
typedef struct { char *dst; size_t cap,used; } TargetHudWriter;
static inline void target_hud_put(TargetHudWriter *w,char c)
{
    if(w->cap && w->used < w->cap-1)w->dst[w->used]=c;
    w->used++;
}
static inline size_t target_hud_decimal(char *dst,size_t cap,const char *prefix,
                                       unsigned magnitude,int negative)
{
    char reverse[10];unsigned digits=0;
    TargetHudWriter w={dst,cap,0};
    do {reverse[digits++]=(char)('0'+magnitude%10u);magnitude/=10u;} while(magnitude);
    while(*prefix)target_hud_put(&w,*prefix++);
    if(negative)target_hud_put(&w,'-');
    while(digits)target_hud_put(&w,reverse[--digits]);
    if(cap)dst[w.used<cap?w.used:cap-1]='\0';
    return w.used;
}
static inline unsigned target_hud_magnitude(int value)
{
    /* Conversion/modular subtraction, never signed -INT_MIN. */
    return value<0 ? 0u-(unsigned)value : (unsigned)value;
}
static inline size_t target_hud_stage(char *d,size_t n,int v)
{return target_hud_decimal(d,n,"STAGE ",target_hud_magnitude(v),v<0);}
static inline size_t target_hud_lives(char *d,size_t n,int v)
{return target_hud_decimal(d,n,"LIVES ",target_hud_magnitude(v),v<0);}
static inline size_t target_hud_bombs(char *d,size_t n,int v)
{return target_hud_decimal(d,n,"BOMB X ",target_hud_magnitude(v),v<0);}
static inline size_t target_hud_power(char *d,size_t n,int v)
{return target_hud_decimal(d,n,"POWER ",target_hud_magnitude(v),v<0);}
static inline size_t target_hud_tick(char *d,size_t n,unsigned v)
{return target_hud_decimal(d,n,"TICK ",v,0);}
static inline size_t target_hud_status(char *d,size_t n,unsigned v)
{return target_hud_decimal(d,n,"STATUS ",v,0);}
#endif
