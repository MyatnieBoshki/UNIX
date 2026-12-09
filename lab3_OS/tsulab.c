#include <linux/init.h>
#include <linux/module.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/time.h>
#include <linux/timekeeping.h>

#define TOMSK_UTC_OFFSET (7 * 3600)

static struct proc_dir_entry *tsulab_entry;

static int tsulab_show(struct seq_file *output, void *data)
{
	time64_t session_start = mktime64(2027, 1, 11, 0, 0, 0) - TOMSK_UTC_OFFSET;
	time64_t remaining = session_start - ktime_get_real_seconds();

	seq_printf(output, "%lld\n", (long long)(remaining > 0 ? remaining : 0));
	return 0;
}

static int __init tsulab_init(void)
{
	tsulab_entry = proc_create_single("tsulab", 0444, NULL, tsulab_show);
	if (!tsulab_entry)
		return -ENOMEM;

	pr_info("Welcome to the Tomsk State University\n");
	return 0;
}

static void __exit tsulab_exit(void)
{
	proc_remove(tsulab_entry);
	pr_info("Tomsk State University forever!\n");
}

module_init(tsulab_init);
module_exit(tsulab_exit);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Expose seconds until the session starts via /proc/tsulab");
