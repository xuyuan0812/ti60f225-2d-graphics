#include "joystick_target_adapter.h"
#include "adapter.h"

static CaAdapter adapter;
static CrBus bus;
static JsOwner owner;
static volatile uint32_t load_active, load_address;
volatile uint32_t controller_state, controller_result;
volatile uint32_t controller_faults, controller_fault_address;
extern int controller_try_load(uintptr_t address, uint32_t *value);
extern const char controller_load_instruction[], controller_load_failed[];

static uint32_t lock_interrupts(void)
{
    uint32_t status;
    __asm__ volatile("csrrci %0, mstatus, 8" : "=r"(status) :: "memory");
    return status;
}
static void unlock_interrupts(uint32_t status)
{
    if (status & 8u) __asm__ volatile("csrsi mstatus, 8" ::: "memory");
}
static int barrier(void *ctx)
{
    (void)ctx;
    __asm__ volatile("fence iorw, iorw" ::: "memory");
    return 1;
}
static int safe_load(void *ctx, uintptr_t address, uint32_t *value)
{
    int ok;
    (void)ctx;
    *value = 0;
    if ((address & 3u) || address < CA_BASE || address > CA_BASE + CA_REG_ID)
        return 0;
    load_address = (uint32_t)address;
    load_active = 1;
    __asm__ volatile("" ::: "memory");
    ok = controller_try_load(address, value);
    __asm__ volatile("" ::: "memory");
    load_active = 0;
    return ok;
}
static int issued_store(void *ctx, uintptr_t address, uint32_t value)
{
    (void)ctx;
    if (address != CA_BASE && address != CA_BASE + 4u) return 0;
    /* Actual uncached CPU store path does not report PSLVERROR as a trap.
     * This says ISSUED only. js_sample verifies capture/ACK by later reads. */
    *(volatile uint32_t *)address = value;
    return 1;
}
int controller_target_fixup(uint32_t cause)
{
    uint32_t epc, bad;
    if (cause != 5u || !load_active) return 0;
    __asm__ volatile("csrr %0, mepc" : "=r"(epc));
    __asm__ volatile("csrr %0, mtval" : "=r"(bad));
    if (epc != (uint32_t)(uintptr_t)controller_load_instruction || bad != load_address)
        return 0;
    controller_faults++;
    controller_fault_address = bad;
    __asm__ volatile("csrw mepc, %0" ::
                     "r"((uint32_t)(uintptr_t)controller_load_failed) : "memory");
    return 1;
}
void joystick_snapshot_start(void)
{
    const CaPlatform platform = {0, safe_load, issued_store, barrier};
    uint32_t status = lock_interrupts();
    /* One attempt per app lifetime. No identity-probe or uncertain-store retry. */
    if (controller_state == 0) {
        js_owner_init(&owner);
        controller_state = ca_init_verified(&adapter, &platform, &bus) ? 1u : 2u;
    }
    unlock_interrupts(status);
}
CrResult joystick_snapshot_take(JsSnapshot *sample)
{
    CrResult result;
    uint32_t status = lock_interrupts();
    *sample = (JsSnapshot){0};
    if (controller_state != 1u) {
        controller_result = (uint32_t)CR_NEEDS_RECOVERY;
        unlock_interrupts(status);
        return CR_NEEDS_RECOVERY;
    }
    result = js_sample(&owner, &bus, sample);
    controller_result = (uint32_t)result;
    if (result != CR_OBSERVED_RETIRED && result != CR_UNSAFE)
        controller_state = 3u; /* No retry until a new app/SoC boot. */
    unlock_interrupts(status);
    return result;
}
