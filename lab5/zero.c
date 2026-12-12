#include <linux/module.h>
#include <linux/blkdev.h>
#include <linux/blk-mq.h>

#define DEV_NAME         "zero_blk"
#define DEV_SIZE_SECTORS 2048       /* 1 MiB */

static struct gendisk *gd;
static int major;

static void zero_submit_bio(struct bio *bio)
{
	struct bio_vec bvec;
	struct bvec_iter iter;

	if (bio_op(bio) != REQ_OP_READ) {
		bio_io_error(bio);
		return;
	}

	bio_for_each_segment(bvec, bio, iter) {
		void *addr = kmap_local_page(bvec.bv_page);

		memset(addr + bvec.bv_offset, 0, bvec.bv_len);
		kunmap_local(addr);
	}
	bio_endio(bio);
}

static const struct block_device_operations zero_fops = {
	.owner      = THIS_MODULE,
	.submit_bio = zero_submit_bio,
};

static int __init zero_init(void)
{
	struct queue_limits lim = { .logical_block_size = 512 };
	int ret;

	major = register_blkdev(0, DEV_NAME);
	if (major < 0)
		return major;

	gd = blk_mq_alloc_disk(NULL, &lim, NULL);
	if (IS_ERR(gd)) {
		ret = PTR_ERR(gd);
		goto err_unreg;
	}

	gd->major       = major;
	gd->first_minor = 0;
	gd->fops        = &zero_fops;
	set_capacity(gd, DEV_SIZE_SECTORS);
	strscpy(gd->disk_name, DEV_NAME, DISK_NAME_LEN);

	ret = add_disk(gd);
	if (ret)
		goto err_put;

	pr_info("zero_blk: major=%d, %d sectors\n", major, DEV_SIZE_SECTORS);
	return 0;

err_put:
	put_disk(gd);
err_unreg:
	unregister_blkdev(major, DEV_NAME);
	return ret;
}

static void __exit zero_exit(void)
{
	del_gendisk(gd);
	put_disk(gd);
	unregister_blkdev(major, DEV_NAME);
	pr_info("zero_blk: unloaded\n");
}

module_init(zero_init);
module_exit(zero_exit);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Read-only block device that returns zeros (like /dev/zero)");