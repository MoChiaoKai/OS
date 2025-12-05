#include <linux/module.h>     
#include <linux/init.h>     
#include <linux/fs.h>        
#include <linux/device.h>     
#include <linux/uaccess.h>    
#include <linux/slab.h>   
#include <linux/mutex.h>    
#include <linux/sched/signal.h>
#include <linux/time.h>
#include <linux/time_namespace.h>
#include <linux/kernel.h>   
#include <linux/utsname.h>    
#include <linux/mm.h>        
#include <linux/cpu.h>      
#include <linux/string.h>
#include <asm/tlbflush.h> 
#include <linux/kdev_t.h> 
#include <linux/cdev.h> 
#include <linux/delay.h> 
#include <linux/uaccess.h>
#include <linux/sched.h>  //copy_to/from_user() 

#define KFETCH_NUM_INFO  6
#define KFETCH_RELEASE   (1 << 0)
#define KFETCH_NUM_CPUS  (1 << 1)
#define KFETCH_CPU_MODEL (1 << 2)
#define KFETCH_MEM       (1 << 3)
#define KFETCH_UPTIME    (1 << 4)
#define KFETCH_NUM_PROCS (1 << 5)
#define KFETCH_FULL_INFO ((1 << KFETCH_NUM_INFO) - 1)

static unsigned int kfetch_mask = KFETCH_FULL_INFO;

#define MAX_BUFFER_SIZE 2048

static char kfetch_buf[MAX_BUFFER_SIZE];

#define DRIVER_NAME "kfetch_mod"
#define DEVICE_NAME "kfetch"

static const char *info_labels[] = {
    "Kernel: ",
    "CPUs:   ",
    "CPU:    ",
    "Mem:    ",
    "Procs:  ",
    "Uptime: ",
};

dev_t dev = 0;
static struct class* dev_class;
static struct cdev etx_cdev;

static int __init kfetch_driver_init(void);
static void __exit kfetch_driver_exit(void);

static int kfetch_open(struct inode *inode, struct file *file);
static int kfetch_release(struct inode *inode, struct file *file);
static ssize_t kfetch_read(struct file *filp, char __user *buf, size_t len, loff_t *off);
static ssize_t kfetch_write(struct file *filp, const char __user *buf, size_t len, loff_t *off);

static struct file_operations fops =
{
    .owner = THIS_MODULE,
    .open = kfetch_open,
    .read = kfetch_read,
    .write = kfetch_write,
    .release = kfetch_release,
};

DEFINE_MUTEX(kfetch_mutex);

static const char *kfetch_logo[] = {
    "                    ",
    "        .-.         ",
    "       (.. |        ",
    "       <>  |        ",
    "      / --- \\       ",
    "     ( |   | )      ",
    "   |\\\\_)__(_//|     ",
    "  <__)------(__>    ",
    NULL
};

static int calculate_thread_num(void){
    int count = 0;

    struct task_struct* task;
    for_each_process(task){
        count++;
    }
    
    return count;
}


static int kfetch_open(struct inode *inode, struct file *file){
    mutex_lock(&kfetch_mutex);

    pr_info("%s: Device open\n", DEVICE_NAME);
    return 0;
}

static ssize_t kfetch_read(struct file *filp, char __user *buf, size_t len, loff_t *off){
    int bytes_read = 0;
    char info_lines[KFETCH_NUM_INFO][80];
    const char *hostname = utsname()->nodename;
    int host_len = strlen(hostname);
    int current_mask = kfetch_mask;

    if (*off > 0){
        return 0;
    }

    if (kfetch_mask & KFETCH_RELEASE){
        snprintf(info_lines[0], 80, "%s%s", info_labels[0], utsname() -> release);
    }

    if (kfetch_mask & KFETCH_NUM_CPUS){
        int online_cpus = num_online_cpus();
        int total_cpus = num_possible_cpus();

        snprintf(info_lines[1], 80, "%s%d / %d", info_labels[1],online_cpus, total_cpus);
    }

    if (kfetch_mask & KFETCH_CPU_MODEL){
        snprintf(info_lines[2], 80,"%s%s", info_labels[2], utsname() -> machine);
    }

    if (kfetch_mask & KFETCH_MEM){
        struct sysinfo si;
        si_meminfo(&si);

        long total_mem_mb = (si.totalram * si.mem_unit) >> 20;
        long free_mem_mb = (si.freeram * si.mem_unit) >> 20;

        snprintf(info_lines[3], 80,"%s%lu MB / %lu MB", info_labels[3], free_mem_mb, total_mem_mb);
    }

    if (kfetch_mask & KFETCH_NUM_PROCS){
        int num_procs = calculate_thread_num();

        snprintf(info_lines[4], 80, "%s%d", info_labels[4], num_procs);
    }

    if (kfetch_mask & KFETCH_UPTIME){
        struct timespec64 uptime;
        ktime_get_boottime_ts64(&uptime);
        unsigned long uptime_second = uptime.tv_sec;
        unsigned int uptime_minutes = (unsigned int)(uptime_second / 60);

        snprintf(info_lines[5], 80, "%s%u mins", info_labels[5], uptime_minutes);
    }

     const int info_order_map[KFETCH_NUM_INFO] = { 
        0,
        2, 
        1, 
        3, 
        4, 
        5  
    };

    const unsigned int required_bit_for_data[KFETCH_NUM_INFO] = { 
        KFETCH_RELEASE,
        KFETCH_CPU_MODEL, // Line 1: 檢查 Model 的位元
        KFETCH_NUM_CPUS,  // Line 2: 檢查 Num 的位元
        KFETCH_MEM,
        KFETCH_NUM_PROCS,
        KFETCH_UPTIME
    };

    int active_info_indices[KFETCH_NUM_INFO];
    int active_count = 0;

    for (int i = 0; i < KFETCH_NUM_INFO; i++) {

        unsigned int bit_to_check = required_bit_for_data[i];

        if (current_mask & bit_to_check) {
            active_info_indices[active_count++] = info_order_map[i];
        }
    }

    int info_ptr = 0;

    for (int i = 0; i < 8; i++){

        bytes_read += snprintf(kfetch_buf + bytes_read, MAX_BUFFER_SIZE - bytes_read, "%s", kfetch_logo[i]);

        if (i == 0){
            bytes_read += snprintf(kfetch_buf + bytes_read, MAX_BUFFER_SIZE - bytes_read, "   %s", hostname);
        }
        else if (i == 1){
            bytes_read += snprintf(kfetch_buf + bytes_read, MAX_BUFFER_SIZE - bytes_read, "   ");
            for (int j = 0; j < host_len; j++){
                kfetch_buf[bytes_read++] = '-';
            }
        }
        else if (info_ptr < active_count && i >= 2){
            int data_idx = active_info_indices[info_ptr];
            
            bytes_read += snprintf(kfetch_buf + bytes_read, MAX_BUFFER_SIZE - bytes_read, "   %s", info_lines[data_idx]);
            
            info_ptr++;
        }

        bytes_read += snprintf(kfetch_buf + bytes_read, MAX_BUFFER_SIZE - bytes_read, "\n");
    }

    if (copy_to_user(buf, kfetch_buf, bytes_read)){
        pr_err("%s: Failed to copy data to user", DEVICE_NAME);
        return -EFAULT;
    }

    *off += bytes_read;
    return bytes_read;
}

static ssize_t kfetch_write(struct file *filp, const char *buf, size_t len, loff_t *off){
    int mask_info;

    if (copy_from_user(&mask_info, buf, len)){
        pr_alert("Failed to copy data from user");
        return -EFAULT;
    }

    kfetch_mask = mask_info & KFETCH_FULL_INFO;

    pr_info("%s: Information mask set to %x", DEVICE_NAME, kfetch_mask);
    
    return len;
}

static int kfetch_release(struct inode *inode, struct file *file){
    mutex_unlock(&kfetch_mutex);

    pr_info("%s: Device release\n", DEVICE_NAME);
    return 0;
}

static int __init kfetch_driver_init(void){
    if (alloc_chrdev_region(&dev, 0, 1, DRIVER_NAME) < 0){
        printk(KERN_ALERT "kfetch_mod: Cannot allocate major number\n");
        return -1;
    }

    pr_info("kfetch_mod: Major = %d, Minor = %d \n", MAJOR(dev), MINOR(dev));

    cdev_init(&etx_cdev, &fops);
    etx_cdev.owner = THIS_MODULE;

    if ((cdev_add(&etx_cdev, dev, 1)) < 0){
        pr_err(KERN_ALERT "kfetch_mod: Cannot add the device to the system\n");
        goto r_unreg;
    }

    if ((dev_class = class_create("kfetch_class")) == NULL){
        pr_err("Cannot create class\n");
        goto r_del;
    }

    if (device_create(dev_class, NULL, dev, NULL, DEVICE_NAME) == NULL){
        pr_err("Cannot create device\n");
        goto r_class;
    }

    return 0;

    r_class:
        class_destroy(dev_class);
    r_del:
        cdev_del(&etx_cdev);
    r_unreg:
        unregister_chrdev_region(dev, 1);
        return -1;
}

static void __exit kfetch_driver_exit(void){
    device_destroy(dev_class, dev);
    class_destroy(dev_class);
    cdev_del(&etx_cdev);
    unregister_chrdev_region(dev, 1);
    pr_info("Device Driver Remove DONE!!!");
}

module_init(kfetch_driver_init);
module_exit(kfetch_driver_exit);

MODULE_LICENSE("GPL v2");
MODULE_AUTHOR("Mo_314512057");