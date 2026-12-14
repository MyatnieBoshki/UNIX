#define pr_fmt(fmt) KBUILD_MODNAME ": " fmt

#include <linux/delay.h>
#include <linux/init.h>
#include <linux/module.h>
#include <linux/proc_fs.h>
#include <linux/random.h>
#include <linux/seq_file.h>
#include <linux/time.h>
#include <linux/timekeeping.h>
#include <linux/workqueue.h>

#define TOMSK_UTC_OFFSET (7 * 3600)
#define JOB_COUNT 5
#define MAX_ACTIVE 2

struct lab_work {
	struct work_struct work;
	unsigned int id;
	unsigned int stages;
	unsigned int delay_ms;
};

static struct proc_dir_entry *tsulab_entry;
static struct workqueue_struct *queue;
static struct lab_work jobs[JOB_COUNT];

static int tsulab_show(struct seq_file *output, void *data)
{
	time64_t session_start = mktime64(2027, 1, 11, 0, 0, 0) - TOMSK_UTC_OFFSET;
	time64_t remaining = session_start - ktime_get_real_seconds();

	seq_printf(output, "%lld\n", (long long)(remaining > 0 ? remaining : 0));
	return 0;
}

static void lab_work_handler(struct work_struct *work)
{
	struct lab_work *job = container_of(work, struct lab_work, work);
	unsigned int stage;

	for (stage = 1; stage <= job->stages; ++stage) {
		pr_info("job %u: stage %u/%u (%u ms)\n",
			job->id, stage, job->stages, job->delay_ms);
		msleep(job->delay_ms);
	}
	pr_info("job %u: completed\n", job->id);
}

static int __init tsulab_init(void)
{
	unsigned int i;

	queue = alloc_workqueue("lab4_queue", WQ_UNBOUND, MAX_ACTIVE);
	if (!queue)
		return -ENOMEM;

	tsulab_entry = proc_create_single("tsulab", 0444, NULL, tsulab_show);
	if (!tsulab_entry) {
		destroy_workqueue(queue);
		return -ENOMEM;
	}

	pr_info("Welcome to the Tomsk State University\n");
	for (i = 0; i < JOB_COUNT; ++i) {
		struct lab_work *job = &jobs[i];

		job->id = i + 1;
		job->stages = get_random_u32_inclusive(2, 4);
		job->delay_ms = get_random_u32_inclusive(1100, 1500);
		INIT_WORK(&job->work, lab_work_handler);
		queue_work(queue, &job->work);
	}
	pr_info("queued %u jobs, max_active=%u\n", JOB_COUNT, MAX_ACTIVE);
	return 0;
}

static void __exit tsulab_exit(void)
{
	proc_remove(tsulab_entry);
	pr_info("waiting for all jobs\n");
	flush_workqueue(queue);
	destroy_workqueue(queue);
	pr_info("all %u jobs completed, queue destroyed\n", JOB_COUNT);
	pr_info("Tomsk State University forever!\n");
}

module_init(tsulab_init);
module_exit(tsulab_exit);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("TSU lab 4: session countdown and multi-stage workqueue jobs");
