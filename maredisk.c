#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/init.h>
#include <linux/fs.h>
#include <linux/blkdev.h>
#include <linux/bio.h>
#include <linux/blk-mq.h>

#define DEV_NAME        "maredisk" 
#define SECTOR_SIZE_BYTES     512

#define SECTOR_COUNT    65534
#define MINOR_COUNT     16


static int major;

struct maredisk_dev {
    size_t size;
    u8 *data;
    struct gendisk *gd;
    struct blk_mq_tag_set tag_set;
};

static struct maredisk_dev *device;

static blk_status_t maredisk_request(struct blk_mq_hw_ctx *hctx, const struct blk_mq_queue_data *bd) {
    return BLK_STS_OK;
}

static const struct block_device_operations maredisk_fops = {
    .owner = THIS_MODULE
};

static const struct blk_mq_ops maredisk_mq_ops = {
    .queue_rq = maredisk_request,
};

static int __init maredisk_init(void) {
    int status = register_blkdev(0, DEV_NAME);
    if (status < 0) {
        printk(KERN_ERR "unable to register maredisk\n");
        return -EBUSY;
    }
    major = status;
    printk("maredisk registered with major %d\n", major);

    device = kzalloc(sizeof(struct maredisk_dev), GFP_KERNEL);
    if (!device) {
        printk(KERN_ERR "maredisk: device allocation failure\n");
        unregister_blkdev(major, DEV_NAME);
        return -ENOMEM;
    }

    memset(device, 0, sizeof(struct maredisk_dev));
    device->size = SECTOR_COUNT * SECTOR_SIZE_BYTES;
    device->data = kvmalloc(device->size, GFP_KERNEL);
    if (!device->data) {
        printk (KERN_ERR "maredisk: data allocation failure\n");
        kvfree(device);
        unregister_blkdev(major, DEV_NAME);
        return -ENOMEM;
    }
    printk("maredisk alloc success\n");


    device->tag_set.ops = &maredisk_mq_ops;
    device->tag_set.nr_hw_queues = 1;
    device->tag_set.queue_depth = 128;
    device->tag_set.numa_node = NUMA_NO_NODE;
    device->tag_set.cmd_size = 0;
    device->tag_set.driver_data = NULL;
    int err = blk_mq_alloc_tag_set(&device->tag_set);
    if (err) {
        printk(KERN_ERR "maredisk: queue init failure\n");
        kvfree(device);
        unregister_blkdev(major, DEV_NAME);
        return err;
    }
    printk("maredisk queue success\n");

    struct queue_limits lim = {};
    device->gd = blk_mq_alloc_disk(&device->tag_set, &lim, NULL);
    if (IS_ERR(device->gd)) {
        printk(KERN_ERR "maredisk: gendisk init failure\n");
        blk_mq_free_tag_set(&device->tag_set);
        kvfree(device);
        unregister_blkdev(major, DEV_NAME);
        return PTR_ERR(device->gd);
    }
    printk("maredisk gendisk success\n");

    device->gd->major = major;
    device->gd->first_minor = 0;
    device->gd->minors = 1;
    device->gd->fops = &maredisk_fops;
    device->gd->private_data = device;
    snprintf(device->gd->disk_name, 32, "maredisk");

    device->gd->flags |= GENHD_FL_NO_PART;

    printk("before add\n");

    set_capacity(device->gd, SECTOR_COUNT);
    err = add_disk(device->gd);
    if (err) {
        printk(KERN_ERR "maredisk: failed to add disk\n");
        put_disk(device->gd);
        blk_mq_free_tag_set(&device->tag_set);
        kvfree(device);
        unregister_blkdev(major, DEV_NAME);
        return err;
    }

    printk("maredisk init success\n");
    return 0;
}

static void __exit maredisk_exit(void) {
    if (device->gd) {
        del_gendisk(device->gd);
        put_disk(device->gd);
        printk("maredisk removed gendisk\n");
    }

    blk_mq_free_tag_set(&device->tag_set);
    printk("maredisk removed tagset\n");

    unregister_blkdev(major, DEV_NAME);
    printk("maredisk unregistered\n");
    if (device->data) {
        kvfree(device->data);
        printk("maredisk free space\n");
    }

    if (device) {
        kvfree(device);
        printk("maredisk free device\n");
    }

}

module_init(maredisk_init);
module_exit(maredisk_exit);


MODULE_LICENSE("GPL");
