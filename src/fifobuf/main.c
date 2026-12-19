#include <linux/kernel.h>
#include <linux/cdev.h>
#include <linux/module.h>
#include <linux/fs.h>
#include <linux/uaccess.h>
#include <linux/slab.h>
#include <linux/device.h>  

#define DEVICE_NAME "fifobuf"

#define MAX_MEMORY_SIZE 1024  // 1 KB

struct fifobuf_device {
    char *memory;
    size_t size;
};

static struct fifobuf_device *dev_data = NULL;
static dev_t dev_number;
struct cdev fifobuf_cdev;

static int fifobuf_open(struct inode *inode, struct file *file);
static int fifobuf_close(struct inode *inode, struct file *file);
static ssize_t fifobuf_read(struct file *file, char __user *buf, size_t count, loff_t *offset);
static ssize_t fifobuf_write(struct file *file, const char __user *buf, size_t count, loff_t *offset);

int head = 0; 
int tail = 0;

static struct file_operations fops = {
    .owner = THIS_MODULE,
    .open = fifobuf_open,
    .release = fifobuf_close,
    .read = fifobuf_read,
    .write = fifobuf_write,
};

static int fifobuf_open(struct inode *inode, struct file *file) {
    printk(KERN_INFO "%s device [%d, %d] opened with flags=%d\n", 
            __func__, MAJOR(dev_number), MINOR(dev_number), file->f_flags);
    return 0;
}

static int fifobuf_close(struct inode *inode, struct file *file) {
    printk(KERN_INFO "%s device [%d, %d] closed\n", 
            __func__, MAJOR(dev_number), MINOR(dev_number));
    return 0;
}

static ssize_t fifobuf_read(struct file *file, char __user *buf, size_t count, loff_t *offset) {
    ssize_t bytes_to_read;
    int part;
    if(dev_data->size == 0){
        printk(KERN_ERR "%s error: nothing to read\n", __func__);
        return -EAGAIN;
    }
    bytes_to_read = count > dev_data->size? dev_data->size: count;

    // <tail------------------head                        >
    // <tail[bytes_to_read]---head                        >
    // <               tail---head                        >
    if( (tail+bytes_to_read-1) < MAX_MEMORY_SIZE ){
        if (copy_to_user(buf, dev_data->memory+tail, bytes_to_read)) {
            printk(KERN_ERR "%s error: copy_to_user failed\n", __func__);
            return -EFAULT;
        }
        tail += bytes_to_read;
        if(tail == MAX_MEMORY_SIZE) tail = 0;
    } else { // <[bytes_to_read - part]--head        tail[part]>
        part = MAX_MEMORY_SIZE - tail;
        if (copy_to_user(buf, dev_data->memory+tail, part)) {
            printk(KERN_ERR "%s error: copy_to_user failed\n", __func__);
            return -EFAULT;
        }

        if (copy_to_user(buf+part, dev_data->memory, bytes_to_read-part)) {
            printk(KERN_ERR "%s error: copy_to_user failed\n", __func__);
            return -EFAULT;
        }
        tail = bytes_to_read-part-1;
    }
    dev_data->size -= bytes_to_read;
    printk(KERN_INFO "%s: head=%d tail=%d size=%ld\n", __func__, head, tail, dev_data->size);
    printk(KERN_INFO "%s: %ld Bytes read successfully\n", __func__, bytes_to_read);
    return bytes_to_read;
}

static ssize_t fifobuf_write(struct file *file, const char __user *buf, size_t count, loff_t *offset) {
    ssize_t bytes_to_write;
    size_t size_left = MAX_MEMORY_SIZE - dev_data->size;
    int part;
    if(dev_data->memory == NULL){
        dev_data->memory = kzalloc(MAX_MEMORY_SIZE, GFP_KERNEL);
        if (!dev_data->memory) return -ENOMEM;
        else printk(KERN_INFO "%s dev_data->memory successfully allocated\n", __func__);
    }

    if (size_left == 0) {
        printk(KERN_ERR "%s error: Memory is full\n", __func__);
        return -ENOSPC;
    }

    if (count > MAX_MEMORY_SIZE) {
        printk(KERN_ERR "%s error: the size of data is too big\n", __func__);
        return -EINVAL;
    } else if (count > MAX_MEMORY_SIZE - dev_data->size) {
        printk(KERN_ERR "%s error: memory doesn't have enough space for data\n", __func__);
        return -ENOSPC;
    } else {
        bytes_to_write = count;
    }

    // <tail------------------head                        >
    // <tail------------------head[bytes_to_write]        >
    // <tail--------------------------------------head    >
    // OR
    // <--head[bytes_to_write]                    tail---->
    if( (head+bytes_to_write-1) < MAX_MEMORY_SIZE ){
        if (copy_from_user(dev_data->memory+head, buf, bytes_to_write)) {
            printk(KERN_ERR "%s error: copy_from_user failed\n", __func__);
            return -EFAULT;
        }
        head += bytes_to_write;
        if(head == MAX_MEMORY_SIZE) head = 0;
    } else { 
    // <[bytes_to_write-part]      tail----------head[part]>
        part = MAX_MEMORY_SIZE-head;
        if (copy_from_user(dev_data->memory+head, buf, part)) {
            printk(KERN_ERR "%s error: copy_from_user failed\n", __func__);
            return -EFAULT;
        }

        if (copy_from_user(dev_data->memory, buf+part, bytes_to_write-part)) {
            printk(KERN_ERR "%s error: copy_from_user failed\n", __func__);
            return -EFAULT;
        }
        head = bytes_to_write-part;
    } 
    dev_data->size += bytes_to_write;
    printk(KERN_INFO "%s: head=%d tail=%d size=%ld\n", __func__, head, tail, dev_data->size);
    printk(KERN_INFO "%s: %ld Bytes read successfully\n", __func__, bytes_to_write);
    return bytes_to_write;

}

static int __init fifobuf_init(void) {
    // Called when module is loaded
    int ret = alloc_chrdev_region(&dev_number, 0, 1, DEVICE_NAME); // 0, 1 := baseminor, count_minor
    if (ret < 0) {
        printk( KERN_ERR "%s error: alloc_chrdev_region\n", __func__);
        return ret;
    }
    
    cdev_init(&fifobuf_cdev, &fops);
    fifobuf_cdev.owner = THIS_MODULE;

    ret = cdev_add(&fifobuf_cdev, dev_number, 1); // 1 := count_minor
    if(ret < 0) {
        printk(KERN_ERR "%s error: cdev_add\n", __func__);
        return ret;
    }

    dev_data = kzalloc(sizeof(struct fifobuf_device), GFP_KERNEL);
    if (!dev_data){
        printk( KERN_ERR "%s error: kzalloc\n", __func__);
        return -ENOMEM; 
    } 

    printk(KERN_INFO "%s fifobuf module is successfully initialized with major=%d\n", __func__, MAJOR(dev_number));
    return 0;
}

static void __exit fifobuf_exit(void) {
    kfree(dev_data->memory);
    kfree(dev_data);

    cdev_del(&fifobuf_cdev);
    printk(KERN_INFO "%s fifobuf_cdev deleted\n", __func__);

    unregister_chrdev_region(dev_number, 1); // 1 := count_devToDeregister
    printk(KERN_INFO "%s fifobuf module successfully unloaded\n", __func__);
}

module_init(fifobuf_init);
module_exit(fifobuf_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("reverie11");
MODULE_DESCRIPTION("Simple FIFO Buffer Management Kernel Module");
MODULE_VERSION("0.1");


