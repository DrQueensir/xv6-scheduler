//futher more modifications
#ifndef XV6_CFS_H
#define XV6_CFS_H

struct proc;

void cfs_init(void);
void cfs_enqueue(struct proc *p, int normalize);
struct proc *cfs_peek(void);
int cfs_take(struct proc *p);

#endif
