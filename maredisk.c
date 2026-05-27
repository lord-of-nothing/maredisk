#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/init.h>
#include <linux/fs.h>
#include <linux/blkdev.h>
#include <linux/bio.h>
#include <linux/blk-mq.h>

#define DEV_NAME        "maredisk" 
#define SECTOR_SIZE_BYTES     512 // упаси нас господи от других размеров сектора

#define MINOR_COUNT     16

static size_t disk_size_mb = 256;
module_param(disk_size_mb, ulong, 0444);

static int major;

struct maredisk_dev {
    size_t size;
    u8 *data;
    struct gendisk *gd;
    struct blk_mq_tag_set tag_set;
    //spinlock_t lock;
};

static struct maredisk_dev *device;

static int maredisk_open(struct gendisk* disk, blk_mode_t mode) {
    /* ничего не делает */
    struct maredisk_dev *dev = disk->private_data;
    if (!dev) {
        return -ENXIO;
    }

    pr_debug("maredisk: open\n");
    return 0;
}

static void maredisk_release(struct gendisk* disk) {
    /* ещё более ничего не делает, literally me весь семестр */
    struct maredisk_dev *dev = disk->private_data;
    if (dev) {
        pr_debug("maredisk: release\n");
    }
}

static blk_status_t maredisk_request(struct blk_mq_hw_ctx *hctx, const struct blk_mq_queue_data *bd) {
    struct request *rq = bd->rq;
    struct req_iterator iter;
    struct bio_vec bvec;
    struct maredisk_dev *dev = hctx->queue->queuedata;
    loff_t offset = blk_rq_pos(rq) << SECTOR_SHIFT;

    blk_mq_start_request(rq);
    if (req_op(rq) != REQ_OP_READ && req_op(rq) != REQ_OP_WRITE) {
        blk_mq_end_request(rq, BLK_STS_NOTSUPP);
        return BLK_STS_OK;
    }

    if (offset + blk_rq_bytes(rq) > dev->size) {
        blk_mq_end_request(rq, BLK_STS_IOERR);
        return BLK_STS_OK;
    }
    
    unsigned long flags;
    rq_for_each_bvec(bvec, rq, iter) {
        void *kpage = kmap_local_page(bvec.bv_page);
        void *kbuff = kpage + bvec.bv_offset;
        void *disk_ptr = dev->data + offset;
        
        //spin_lock_irqsave(&dev->lock, flags);
        if (rq_data_dir(rq) == WRITE) {
            memcpy(disk_ptr, kbuff, bvec.bv_len);
        } else {
            memcpy(kbuff, disk_ptr, bvec.bv_len);
        }
        //spin_unlock_irqrestore(&dev->lock, flags);

        kunmap_local(kpage);
        offset += bvec.bv_len;
    }
    blk_mq_end_request(rq, BLK_STS_OK);
    return BLK_STS_OK;
}

static const struct block_device_operations maredisk_fops = {
    .owner = THIS_MODULE,
    .open = maredisk_open,
    .release = maredisk_release,
};

static const struct blk_mq_ops maredisk_mq_ops = {
    .queue_rq = maredisk_request,
};

static int __init maredisk_init(void) {
    int err = register_blkdev(0, DEV_NAME);
    if (err < 0) {
        pr_err("maredisk: unable to register\n");
        return err;
    }
    major = err;
    pr_info("maredisk registered with major %d\n", major);


    device = kzalloc(sizeof(struct maredisk_dev), GFP_KERNEL);
    if (!device) {
        pr_err("maredisk: device allocation failure\n");
        err = -ENOMEM;
        goto unregisterDevice;
    }
    pr_info("maredisk device alloc success\n");

    size_t sector_count = disk_size_mb * 1024 * 1024 / SECTOR_SIZE_BYTES;
    device->size = sector_count * SECTOR_SIZE_BYTES;
    device->data = kvzalloc(device->size, GFP_KERNEL);
    if (!device->data) {
        pr_err("maredisk: data allocation failure\n");
        err = -ENOMEM;
        goto freeDevice;
    }
    pr_info("maredisk alloc success\n");


    device->tag_set.ops = &maredisk_mq_ops;
    //device->tag_set.nr_hw_queues = num_online_cpus();
    device->tag_set.nr_hw_queues = 1; // :=)
    device->tag_set.queue_depth = 128;
    device->tag_set.numa_node = NUMA_NO_NODE;
    device->tag_set.cmd_size = 0;
    device->tag_set.driver_data = NULL;
    err = blk_mq_alloc_tag_set(&device->tag_set);
    if (err) {
        pr_err( "maredisk: queue init failure\n");
        goto freeData;
    }
    pr_info("maredisk queue success\n");


    struct queue_limits lim = {};
    lim.physical_block_size = SECTOR_SIZE_BYTES;
    lim.logical_block_size = SECTOR_SIZE_BYTES;
    device->gd = blk_mq_alloc_disk(&device->tag_set, &lim, device);
    if (IS_ERR(device->gd)) {
        pr_err("maredisk: gendisk init failure\n");
        err = PTR_ERR(device->gd);
        goto freeTagSet;
    }
    pr_info("maredisk gendisk success\n");

    // spin_lock_init(&device->lock);
    device->gd->major = major;
    device->gd->first_minor = 0;
    device->gd->minors = MINOR_COUNT;
    device->gd->fops = &maredisk_fops;
    device->gd->private_data = device;
    snprintf(device->gd->disk_name, 32, DEV_NAME);
    set_capacity(device->gd, sector_count);
    err = add_disk(device->gd);
    if (err) {
        pr_err("maredisk: failed to add disk\n");
        goto putDisk;
    }

    pr_info("maredisk init success\n");
    return 0;

putDisk:
    put_disk(device->gd);
freeTagSet:
    blk_mq_free_tag_set(&device->tag_set);
freeData:
    kvfree(device->data);
freeDevice:
    kvfree(device);
unregisterDevice:
    unregister_blkdev(major, DEV_NAME);
    return err;

}

static void __exit maredisk_exit(void) {
    del_gendisk(device->gd);
    put_disk(device->gd);
    pr_info("maredisk removed gendisk\n");

    blk_mq_free_tag_set(&device->tag_set);
    pr_info("maredisk removed tagset\n");

    unregister_blkdev(major, DEV_NAME);
    pr_info("maredisk unregistered\n");
 
    kvfree(device->data);
    pr_info("maredisk free space\n");

    kvfree(device);
    pr_info("maredisk free device\n");
}

module_init(maredisk_init);
module_exit(maredisk_exit);


MODULE_LICENSE("GPL");
