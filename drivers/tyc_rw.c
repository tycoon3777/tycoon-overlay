#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/proc_fs.h>
#include <linux/uaccess.h>
#include <linux/sched.h>
#include <linux/sched/task.h>
#include <linux/mm.h>
#include <linux/slab.h>
#include <linux/pid.h>
#include <linux/version.h>

#define PROC_NAME "tyc_rw"
static struct proc_dir_entry *ent;
static int g_pid, g_size, g_is_write;
static unsigned long g_addr;
static char *g_buf;

static ssize_t tyc_write(struct file *f, const char __user *u, size_t n, loff_t *o) {
    char cmd[4096];
    int pid, size, i;
    unsigned long addr;
    char *p;
    if (n > sizeof(cmd) - 1) n = sizeof(cmd) - 1;
    if (copy_from_user(cmd, u, n)) return -EFAULT;
    cmd[n] = 0;

    if (cmd[0] == 'R') {
        if (sscanf(cmd + 1, "%d %lx %d", &pid, &addr, &size) != 3) return -EINVAL;
        g_pid = pid; g_addr = addr; g_size = size; g_is_write = 0;
        return n;
    }
    if (cmd[0] == 'W') {
        struct task_struct *t;
        if (sscanf(cmd + 1, "%d %lx", &pid, &addr) != 2) return -EINVAL;
        p = strchr(cmd + 1, ' ');
        if (!p) return -EINVAL;
        p = strchr(p + 1, ' ');
        if (!p) return -EINVAL;
        p++;
        g_size = 0;
        while (p[0] && p[1] && g_size < (int)sizeof(cmd) / 2) {
            unsigned int b;
            char h[3] = {p[0], p[1], 0};
            if (sscanf(h, "%x", &b) != 1) break;
            g_buf[g_size++] = (char)b;
            p += 2;
        }
        t = pid_task(find_vpid(pid), PIDTYPE_PID);
        if (!t) return -ESRCH;
        access_process_vm(t, addr, g_buf, g_size, FOLL_WRITE);
        g_is_write = 1;
        return n;
    }
    return -EINVAL;
}

static ssize_t tyc_read(struct file *f, char __user *u, size_t n, loff_t *o) {
    struct task_struct *t;
    int len;
    if (g_is_write || !g_size) return 0;
    len = g_size;
    if ((int)n < len) len = n;
    t = pid_task(find_vpid(g_pid), PIDTYPE_PID);
    if (!t) return -ESRCH;
    if (access_process_vm(t, g_addr, g_buf, len, 0) <= 0) return -EIO;
    if (copy_to_user(u, g_buf, len)) return -EFAULT;
    return len;
}

static const struct proc_ops tyc_ops = {
    .proc_read = tyc_read,
    .proc_write = tyc_write,
};

static int __init tyc_init(void) {
    g_buf = kmalloc(4096, GFP_KERNEL);
    if (!g_buf) return -ENOMEM;
    ent = proc_create(PROC_NAME, 0666, NULL, &tyc_ops);
    if (!ent) { kfree(g_buf); return -ENOMEM; }
    pr_info("tyc_rw loaded\n");
    return 0;
}

static void __exit tyc_exit(void) {
    if (ent) proc_remove(ent);
    kfree(g_buf);
    pr_info("tyc_rw unloaded\n");
}

module_init(tyc_init);
module_exit(tyc_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("TycoOn memory rw");
