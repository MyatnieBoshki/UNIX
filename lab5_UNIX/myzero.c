// SPDX-License-Identifier: GPL-2.0
#include <linux/bio.h>
#include <linux/blkdev.h>
#include <linux/module.h>
#include <linux/sizes.h>

static struct gendisk *myzero_disk;

static void myzero_submit_bio(struct bio *bio)
{
	if (bio_op(bio) != REQ_OP_READ) {
		bio_io_error(bio);
		return;
	}

	zero_fill_bio(bio);
	bio_endio(bio);
}

static const struct block_device_operations myzero_ops = {
	.owner = THIS_MODULE,
	.submit_bio = myzero_submit_bio,
};

static int __init myzero_init(void)
{
	int ret;

	myzero_disk = blk_alloc_disk(NULL, NUMA_NO_NODE);
	if (IS_ERR(myzero_disk))
		return PTR_ERR(myzero_disk);

	myzero_disk->fops = &myzero_ops;
	myzero_disk->flags |= GENHD_FL_NO_PART;
	strscpy(myzero_disk->disk_name, "myzero", DISK_NAME_LEN);
	set_capacity(myzero_disk, SZ_16M >> SECTOR_SHIFT);
	set_disk_ro(myzero_disk, true);

	ret = add_disk(myzero_disk);
	if (ret)
		put_disk(myzero_disk);
	return ret;
}

static void __exit myzero_exit(void)
{
	del_gendisk(myzero_disk);
	put_disk(myzero_disk);
}

module_init(myzero_init);
module_exit(myzero_exit);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Synchronous read-only zero-filled block device");
