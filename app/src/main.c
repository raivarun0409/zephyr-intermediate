#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/task_wdt/task_wdt.h>

LOG_MODULE_REGISTER(homework, LOG_LEVEL_DBG);

#define PRODUCER_PRIORITY       4
#define CONSUMER_PRIORITY       5
#define HEALTH_PRIORITY         6
#define HEALTH_PERIOD           200
#define PRODUCER_PERIOD         150
#define CONSUMER_WORK_MS        50
#define CONSUMER_GET_TIMEOUT_MS 500
#define STACK_SIZE              1024

#define SENSOR_QUEUE_SIZE       12
#define USAGE_WARN_LEVEL        ((SENSOR_QUEUE_SIZE * 3) / 4)

#define WDT_TIMEOUT_MS          1000
#define STUCK_AFTER_ITEMS       20
#define STUCK_DURATION_MS       3000


struct sensor_data {
    int32_t data;
    uint32_t timestamp_ms;
    uint32_t seq;
};

K_MSGQ_DEFINE(sensor_queue, sizeof(struct sensor_data), SENSOR_QUEUE_SIZE, 4);

// fires when consumer doesn't feed WDT in time
void wdt_callback(int channel_id, void *user_data)
{
    LOG_WRN("[WDT] THREAD STUCK! Channel: %d, name: %s, queue used: %u/%u",
            channel_id,
            k_thread_name_get((k_tid_t)user_data),
            k_msgq_num_used_get(&sensor_queue),
            SENSOR_QUEUE_SIZE);
}

// Producer - putting 1 sample into the queue per PRODUCER_PERIOD ms (default 150)
static void sensor_thread_fn(void *p1, void *p2, void *p3)
{
    ARG_UNUSED(p1); ARG_UNUSED(p2); ARG_UNUSED(p3);

    uint32_t seq = 0;
    k_thread_name_set(k_current_get(), "producer");

    while (1) {
        struct sensor_data item = {
            .data = (int32_t)((seq * 10U) % 1000U),
            .timestamp_ms = k_uptime_get_32(),
            .seq = seq,
        };

        int ret = k_msgq_put(&sensor_queue, &item, K_NO_WAIT);
        if (ret == 0) {
            LOG_INF("[PROD] seq=%u, used %u/%u",
                    item.seq,
                    k_msgq_num_used_get(&sensor_queue),
                    SENSOR_QUEUE_SIZE);
        }
        else {
            LOG_WRN("[PROD] queue full -> dropping seq=%u, used %u/%u",
                    item.seq,
                    k_msgq_num_used_get(&sensor_queue),
                    SENSOR_QUEUE_SIZE);
        }
        seq++;
        k_msleep(PRODUCER_PERIOD);
    }
}


// Consumer - feeds WDT after processing each item.
/* After STUCK_AFTER_ITEMS items it sleeps STUCK_DURATION_MS to trigger the WDT and fill the queue.
 * Missed WDT feeds cause the WDT callback to fire signalling stuck consumer after WDT_TIMEOUT_MS.
 * (As the queue reaches up to 75% usage the queue health thread should warn about the queue filling up)
 * Queue fills up and the newest samples are dropped by the producer.
 * After STUCK_DURATION_MS the consumer recovers, processes the samples again and feeds the WDT,
 * which causes the queue to gradually empty up. No more samples are being dropped.
 */
static void consumer_thread_fn(void *p1, void *p2, void *p3)
{
    ARG_UNUSED(p1); ARG_UNUSED(p2); ARG_UNUSED(p3);

    struct sensor_data item;
    uint32_t count = 0;

    k_thread_name_set(k_current_get(), "consumer");

    task_wdt_init(NULL);
    int wdt_chan = task_wdt_add(WDT_TIMEOUT_MS,
                    wdt_callback,
                    (void *)k_current_get()
                );

    if (wdt_chan < 0) {
        LOG_ERR("[CONSUMER] Watchdog channel not registered!");
    }
    else {
        task_wdt_feed(wdt_chan);
    }

    while (1) {
        if (k_msgq_get(&sensor_queue, &item, K_MSEC(CONSUMER_GET_TIMEOUT_MS)) != 0) {
            continue;
        }

        LOG_INF("[CONSUMER] seq=%u data=%d age=%ums",
                item.seq, item.data,
                k_uptime_get_32() - item.timestamp_ms);
        k_msleep(CONSUMER_WORK_MS);         // simulating processing delay
        count++;

        if (wdt_chan >= 0) {
            task_wdt_feed(wdt_chan);
        }

        if (count == STUCK_AFTER_ITEMS) {
            LOG_WRN("[CONSUMER] simulating stall for %d ms (WDT timeout %d ms)",
                    STUCK_DURATION_MS, WDT_TIMEOUT_MS);
            k_msleep(STUCK_DURATION_MS);    // simulating consumer stall
            LOG_WRN("[CONSUMER] resumed, backlog %u/%u",
                    k_msgq_num_used_get(&sensor_queue), SENSOR_QUEUE_SIZE);
        }
    }
}


void health_fn(void *p1, void *p2, void *p3)
{
    ARG_UNUSED(p1); ARG_UNUSED(p2); ARG_UNUSED(p3);

    while (1) {
        uint32_t used = k_msgq_num_used_get(&sensor_queue);

        if (used >= USAGE_WARN_LEVEL) {
            LOG_WRN("[HEALTH] queue used: %u/%u (>=75%%)",
                    used, SENSOR_QUEUE_SIZE);
        }
        else {
            LOG_INF("[HEALTH] queue used: %u/%u",
                    used, SENSOR_QUEUE_SIZE);
        }

        k_msleep(HEALTH_PERIOD);
    }
}


K_THREAD_DEFINE(sensor_thread, STACK_SIZE, sensor_thread_fn,
                NULL, NULL, NULL, PRODUCER_PRIORITY, 0, 0);

K_THREAD_DEFINE(consumer_thread, STACK_SIZE, consumer_thread_fn,
                NULL, NULL, NULL, CONSUMER_PRIORITY, 0, 0);

K_THREAD_DEFINE(health_thread, STACK_SIZE, health_fn,
                NULL, NULL, NULL, HEALTH_PRIORITY, 0, 0);


int main(void)
{
    LOG_INF("=== L5 HW: Resource Constraints and Reliability ===");
    LOG_INF("sensor produces every %dms, consumer stalls for %dms after %d items (WDT %dms)",
            PRODUCER_PERIOD, STUCK_DURATION_MS, STUCK_AFTER_ITEMS, WDT_TIMEOUT_MS);

    return 0;
}
