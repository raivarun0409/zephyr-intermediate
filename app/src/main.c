#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(demo, LOG_LEVEL_DBG);

#define STACK_SIZE 1024

#define PRIO_A      5
#define PRIO_B      5
#define INCREMENTS  1000000

K_THREAD_STACK_DEFINE(stack_a, STACK_SIZE);
K_THREAD_STACK_DEFINE(stack_b, STACK_SIZE);
static struct k_thread thread_a_data;
static struct k_thread thread_b_data;

static struct k_sem done_sem;
static struct k_mutex counter_mutex;
static volatile uint32_t counter=0;

void worker_fn(void *p1, void *p2, void *p3)
{
    const char *name = k_thread_name_get(k_current_get());
    bool use_mutex = (bool)(uintptr_t)p1;

    for (int i=0; i < INCREMENTS; i++) {
        if (use_mutex) {
            k_mutex_lock(&counter_mutex, K_FOREVER);
        }
        counter++;
        if (use_mutex) {
            k_mutex_unlock(&counter_mutex);
        }
    }

    LOG_INF("[%s] finished its work", name);
    k_sem_give(&done_sem);
}

static uint32_t run_phase(bool use_mutex)
{
    const char *phase = use_mutex ? "protected" : "unprotected";

    counter = 0;
    LOG_INF("--- %s run, expected final counter value: %u ---",
        phase, INCREMENTS*2);

    k_thread_create(&thread_a_data, stack_a, K_THREAD_STACK_SIZEOF(stack_a),
                    worker_fn, (void *)(uintptr_t)use_mutex, NULL, NULL,
                    PRIO_A, 0, K_NO_WAIT);
    k_thread_name_set(&thread_a_data, "thread_a");
    k_thread_create(&thread_b_data, stack_b, K_THREAD_STACK_SIZEOF(stack_b),
                    worker_fn, (void *)(uintptr_t)use_mutex, NULL, NULL,
                    PRIO_B, 0, K_NO_WAIT);
    k_thread_name_set(&thread_b_data, "thread_b");

    k_sem_take(&done_sem, K_FOREVER);
    k_sem_take(&done_sem, K_FOREVER);

    k_msleep(50);

    LOG_INF("[%s] actual final counter value: %u", phase, counter);

    if (counter == INCREMENTS*2) {
        LOG_WRN("[%s] No race this run!", phase);
    }
    else {
        LOG_ERR("[%s] Race condition detected! Lost %u updates!",
            phase, INCREMENTS*2 - counter);
    }

    return counter;
}

int main(void)
{
    k_mutex_init(&counter_mutex);
    k_sem_init(&done_sem, 0, 2);

    LOG_INF("Counter unprotected - running...");
    uint32_t unprotected = run_phase(false);
    LOG_INF("Counter protected with mutex - running...");
    uint32_t protected = run_phase(true);


    LOG_INF("Comparison: unprotected=%u protected=%u expected=%u",
        unprotected, protected, INCREMENTS*2);

    return 0;
}
