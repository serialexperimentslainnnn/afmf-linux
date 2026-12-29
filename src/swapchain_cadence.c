/* The cadence of the application's presents, the governor that reads it, and the spare image
 * the next companion goes into. */

#include "swapchain_internal.h"

/* Returns this present's ordinal, which the work thread's governor paces on. */
uint64_t afmf_sc_update_cadence(struct afmf_device* dev, struct afmf_swapchain* sc)
{
    struct timespec now;
    bool have_now = clock_gettime(CLOCK_MONOTONIC, &now) == 0;

    pthread_mutex_lock(&dev->lock);
    /* Cadence is measured between consecutive present calls on the CPU side: enough to size the
     * pacing work, not a measurement of when the frame reached the display. */
    if (have_now)
    {
        if (sc->present_count > 0)
        {
            double dt = elapsed_ms(&sc->last_present, &now);
            sc->frame_time_ms_accum += dt;
            sc->frame_time_samples++;
            /* Smoothed for pacing and the governor: quick enough to follow a scene change,
             * steady enough not to jitter the hold with every frame. Ignores loading pauses,
             * and a single hitch moves it by at most a factor of two: a 100 ms frame in a
             * 6 ms cadence must not turn the next holds into 20 ms ones and trip the fps floor. */
            if (dt < 250.0)
            {
                pthread_mutex_lock(&sc->job_lock); /* the work thread reads it for the governor and the pacing */
                if (sc->frame_ms_ema > 0.0 && dt > 2.0 * sc->frame_ms_ema)
                    dt = 2.0 * sc->frame_ms_ema;
                sc->frame_ms_ema = sc->frame_ms_ema == 0.0 ? dt : 0.9 * sc->frame_ms_ema + 0.1 * dt;
                pthread_mutex_unlock(&sc->job_lock);
            }
        }
        sc->last_present = now;
    }
    sc->present_count++;
    if (sc->frame_time_samples == AFMF_STATS_INTERVAL)
    {
        double n = (double)sc->frame_time_samples;
        double frame_ms = sc->frame_time_ms_accum / n;
        /* Where the application's thread waits (the hook: with AFMF_PROFILE this is the number
         * that says whether the layer costs the game host time), then the layer's two threads. */
#define STATS_LINE                                                                                \
    "swapchain %p: %" PRIu64 " presents, %" PRIu64 " generated, %" PRIu64 " no free image; "    \
    "%.2f ms between presents (%.0f real fps); in the hook %.0f us per present; work thread: "  \
    "slot fence %.0f, acquire %.0f, record %.0f, submit %.0f; presentation thread: present "     \
    "generated %.0f, present real %.0f, refill %.0f, gpu done +%.2f ms, pacing hold %.2f ms; "  \
    "governor step %u"
#define STATS_ARGS                                                                                \
    (void *)sc->handle, sc->present_count, sc->generated, sc->skipped_no_image, frame_ms,       \
        1e3 / frame_ms, 1e3 * sc->hook_ms / n, 1e3 * sc->fence_ms / n, 1e3 * sc->acquire_ms / n, \
        1e3 * sc->record_ms / n, 1e3 * sc->submit_ms / n, 1e3 * sc->present_ms / n,             \
        1e3 * sc->present_real_ms / n, 1e3 * sc->refill_ms / n, sc->gpu_delay_ms / n,           \
        sc->hold_ms / n, sc->governor_step
        pthread_mutex_lock(&sc->job_lock); /* the threads' counters */
        if (afmf_config_get()->profile)
            AFMF_INFO(STATS_LINE, STATS_ARGS);
        else
            AFMF_DEBUG(STATS_LINE, STATS_ARGS);
#undef STATS_LINE
#undef STATS_ARGS
        sc->present_ms = sc->present_real_ms = sc->refill_ms = sc->gpu_delay_ms = sc->hold_ms = 0.0;
        sc->fence_ms = sc->acquire_ms = sc->record_ms = sc->submit_ms = 0.0;
        pthread_mutex_unlock(&sc->job_lock);
        sc->frame_time_ms_accum = 0.0;
        sc->frame_time_samples = 0;
        sc->hook_ms = 0.0;
    }
    uint64_t ordinal = sc->present_count;
    pthread_mutex_unlock(&dev->lock);
    return ordinal;
}

/* How many companions this present gets, after the governor has looked at how late the last
 * generated frame was ready and at the real frame rate. Called with job_lock held. */
uint32_t afmf_sc_governor_companions(struct afmf_swapchain* sc, double last_delay_ms, uint64_t ordinal)
{
    const struct afmf_config* cfg = afmf_config_get();
    uint32_t drops = sc->companions - 1u; /* steps that take one generated frame away each */
    double frame_ms = sc->frame_ms_ema;
    if (cfg->min_fps > 0 && frame_ms > 0.0)
    {
        /* Two thresholds, or a game sitting on the floor turns generation on and off with every
         * frame: doubling lightens the GPU, the rate rises, the floor clears, the companions
         * come back and it drops again. Generation returns once the rate is a tenth above the
         * floor, and the governor's streaks restart: what they counted is from before it. */
        double floor_ms = 1e3 / cfg->min_fps;
        if (!sc->under_floor && frame_ms > floor_ms)
        {
            sc->under_floor = true;
            AFMF_INFO("swapchain %p: below the %u fps floor (%.1f ms between presents): "
                      "companions off until it clears",
                      (void *)sc->handle, cfg->min_fps, frame_ms);
        }
        else if (sc->under_floor && frame_ms < 0.9 * floor_ms)
        {
            sc->under_floor = false;
            sc->late_streak = sc->early_streak = 0;
            AFMF_INFO("swapchain %p: real frame rate cleared the floor (%.1f ms between presents): "
                      "companions back",
                      (void *)sc->handle, frame_ms);
        }
        if (sc->under_floor)
        {
            sc->reduced_frames++;
            return 0;
        }
    }
    if (!cfg->governor || frame_ms <= 0.0)
        return sc->companions;

    double ratio = last_delay_ms / frame_ms;
    uint32_t before = sc->governor_step;
    if (ratio > AFMF_GOVERNOR_LATE)
    {
        sc->early_streak = 0;
        if (++sc->late_streak >= AFMF_GOVERNOR_LATE_FRAMES && sc->governor_step < AFMF_GOVERNOR_STEPS + drops)
        {
            sc->governor_step++;
            sc->late_streak = 0;
        }
    }
    else if (ratio < AFMF_GOVERNOR_EARLY)
    {
        sc->late_streak = 0;
        if (++sc->early_streak >= AFMF_GOVERNOR_EARLY_FRAMES && sc->governor_step > 0)
        {
            sc->governor_step--;
            sc->early_streak = 0;
        }
    }
    /* After the search levels a frame loses its generated frames one at a time down to one;
     * the last two steps thin the companions out, and the reduced frames still enter the
     * history. The frame's own ordinal decides, not the present counter, which the
     * application's thread has moved on by the frames still queued. */
    uint32_t step = sc->governor_step;
    uint32_t dropped = step < 2 ? 0 : step - 1u < drops ? step - 1u : drops;
    uint64_t every = step > drops + 1u ? step - drops : 1;
    if (step != before)
    {
        if (sc->fg != NULL)
            afmf_framegen_set_levels(sc->fg, step >= 1 ? 5u : afmf_framegen_max_levels(sc->fg));
        AFMF_INFO("swapchain %p: governor step %u (generated frame ready %.0f%% into the frame): "
                  "%u generated on one frame in %" PRIu64 ", %s search",
                  (void *)sc->handle, step, 100.0 * ratio, sc->companions - dropped, every,
                  step == 0 ? "full" : "five-level");
    }
    if (ordinal % every != 0)
    {
        sc->reduced_frames++;
        return 0;
    }
    return sc->companions - dropped;
}

/* Acquires the spares that are missing, waiting at most `timeout` for the first of them (0 from
 * the presentation thread: it must not hold the swapchain lock). Caller holds the lock. */
void afmf_sc_spare_refill(struct afmf_device* dev, struct afmf_swapchain* sc, uint64_t timeout)
{
    while (sc->spare_count < sc->companions)
    {
        uint32_t k = sc->spare_count;
        VkResult res = dev->fns.acquire_next_image(dev->handle, sc->handle, timeout, VK_NULL_HANDLE,
                                                   sc->spare_fences[k], &sc->spare_images[k]);
        if (res != VK_SUCCESS && res != VK_SUBOPTIMAL_KHR)
            return;
        sc->spare_count++;
        timeout = 0;
    }
}

/* Hands out up to `want` spares for this frame's companions once the presentation engine has
 * released them, and returns how many; the rest stay for the next frame. Only the acquires and
 * the spares' state need the swapchain lock: the fence wait runs without it, so the presentation
 * thread keeps presenting meanwhile. A refill only uses the fences past `spare_count`, and the
 * ones taken here sit before it until they are reset and moved there, so none is ever raced. */
uint32_t afmf_sc_spare_take(struct afmf_device* dev, struct afmf_swapchain* sc, uint32_t want,
                            uint32_t* images)
{
    /* AFMF_ACQUIRE_TIMEOUT_US bounds the whole wait for released images: the acquires, in
     * slices so the presentation thread keeps its turn (its presents are what free images),
     * then the release fences. */
    uint64_t left = afmf_config_get()->acquire_timeout_ns;
    VkFence fences[AFMF_MAX_COMPANIONS];
    uint32_t count;
    for (;;)
    {
        uint64_t slice = left > AFMF_ACQUIRE_SLICE_NS ? AFMF_ACQUIRE_SLICE_NS : left;
        wsi_take(sc);
        afmf_sc_spare_refill(dev, sc, slice);
        count = sc->spare_count < want ? sc->spare_count : want;
        memcpy(images, sc->spare_images, count * sizeof *images);
        memcpy(fences, sc->spare_fences, count * sizeof *fences);
        wsi_give(sc);
        left -= slice;
        if (count == want || left == 0)
            break;
    }
    if (count == 0)
        return 0;
    /* The release fences get at least a slice even when the acquires spent the whole budget:
     * the images are there, and a companion is worth a millisecond of the work thread. Past
     * it, the frame takes the ones released so far, in order. */
    uint64_t fence_wait = left > AFMF_ACQUIRE_SLICE_NS ? left : AFMF_ACQUIRE_SLICE_NS;
    if (dev->fns.wait_for_fences(dev->handle, count, fences, VK_TRUE, fence_wait) != VK_SUCCESS)
    {
        uint32_t released = 0;
        while (released < count &&
               dev->fns.wait_for_fences(dev->handle, 1, &fences[released], VK_TRUE, 0) == VK_SUCCESS)
            released++;
        count = released;
        if (count == 0)
            return 0;
    }
    (void)dev->fns.reset_fences(dev->handle, count, fences);
    wsi_take(sc);
    for (uint32_t k = 0; k + count < sc->companions; k++)
    {
        sc->spare_images[k] = sc->spare_images[k + count];
        sc->spare_fences[k] = sc->spare_fences[k + count];
    }
    memcpy(sc->spare_fences + sc->companions - count, fences, count * sizeof *fences);
    sc->spare_count -= count;
    wsi_give(sc);
    return count;
}
