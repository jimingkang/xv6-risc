// Adapted from dm-vev/xv6-esp, commit cb2dc6274a1f1ba6839100c509666d9c742b43cf.
// See LICENSE and docs/PORTING.md for the Xtensa/ESP-IDF boundary.
#include "xv6_port.h"
/**
 * @file xlog.c
 * @brief Simple logging implementation for file system.
 *
 * A xlog transaction contains the updates of multiple FS system
 * calls. The logging system only commits when there are
 * no FS system calls active. Thus there is never
 * any reasoning required about whether a commit might
 * write an uncommitted system call's updates to disk.
 *
 * A system call should call begin_op()/end_op() to mark
 * its start and end. Usually begin_op() just increments
 * the count of in-progress FS system calls and returns.
 * But if it thinks the xlog is close to running out, it
 * sleeps until the last outstanding end_op() commits.
 *
 * The xlog is a physical re-do xlog containing disk blocks.
 * The on-disk xlog format:
 *   header block, containing block #s for block A, B, C, ...
 *   block A
 *   block B
 *   block C
 *   ...
 * Log appends are synchronous.
 */


/**
 * @brief Log header structure.
 *
 * Used for both on-disk header and in-memory tracking.
 */
struct logheader {
  /** @brief Number of logged blocks. */
  int n;
  /** @brief Array of block numbers being logged. */
  int block[LOGBLOCKS];
};

/**
 * @brief In-memory xlog state structure.
 */
struct xlog {
  /** @brief Lock protecting xlog state. */
  struct spinlock lock;
  /** @brief Starting block number of xlog on disk. */
  int start;
  /** @brief Number of FS sys calls currently executing. */
  int outstanding;
  /** @brief Whether commit is in progress. */
  int committing;
  /** @brief Device number. */
  int dev;
  /** @brief In-memory xlog header. */
  struct logheader lh;
};

/** @brief Global xlog structure. */
struct xlog xlog;

static void recover_from_log(void);
static void commit(void);

/**
 * @brief Initializes the logging system.
 *
 * @param dev Device number.
 * @param sb  Superblock containing xlog information.
 *
 * @post Log is initialized and recovery is performed.
 *
 * @return None.
 *
 * @error Panics if xlog header is too large for a block.
 */
void
initlog(int dev, struct superblock *sb)
{
  if (sizeof(struct logheader) >= BSIZE)
    panic("initlog: too big logheader");

  initlock(&xlog.lock, "xlog");
  xlog.start = sb->logstart;
  xlog.dev = dev;
  recover_from_log();
}

/**
 * @brief Copies committed blocks from xlog to their home location.
 *
 * @param recovering If non-zero, recovery mode is active.
 *
 * @post Blocks copied from xlog to final location.
 *
 * @return None.
 */
static void
install_trans(int recovering)
{
  int tail;

  for (tail = 0; tail < xlog.lh.n; tail++) {
    if(recovering) {
      printf("recovering tail %d dst %d\n", tail, xlog.lh.block[tail]);
    }
    struct buf *lbuf = bread(xlog.dev, xlog.start+tail+1); // read xlog block
    struct buf *dbuf = bread(xlog.dev, xlog.lh.block[tail]); // read dst
    memmove(dbuf->data, lbuf->data, BSIZE);  // copy block to dst
    bwrite(dbuf);  // write dst to disk
    if(recovering == 0)
      bunpin(dbuf);
    brelse(lbuf);
    brelse(dbuf);
  }
}

/**
 * @brief Reads the xlog header from disk.
 *
 * @post In-memory xlog header populated from disk.
 *
 * @return None.
 */
static void
read_head(void)
{
  struct buf *buf = bread(xlog.dev, xlog.start);
  struct logheader *lh = (struct logheader *) (buf->data);
  int i;
  if(lh->n < 0 || lh->n > LOGBLOCKS)
    panic("invalid log header count");
  xlog.lh.n = lh->n;
  for (i = 0; i < xlog.lh.n; i++) {
    if(lh->block[i] < 0 || (uint)lh->block[i] >= xv6_disk_blocks() ||
       (lh->block[i] >= xlog.start && lh->block[i] <= xlog.start + LOGBLOCKS))
      panic("invalid log replay block");
    xlog.lh.block[i] = lh->block[i];
  }
  brelse(buf);
}

/**
 * @brief Writes the in-memory xlog header to disk.
 *
 * This is point at which the current the true transaction commits.
 *
 * @post Log header written to disk.
 *
 * @return None.
 */
static void
write_head(void)
{
  struct buf *buf = bread(xlog.dev, xlog.start);
  struct logheader *hb = (struct logheader *) (buf->data);
  int i;
  hb->n = xlog.lh.n;
  for (i = 0; i < xlog.lh.n; i++) {
    hb->block[i] = xlog.lh.block[i];
  }
  bwrite(buf);
  brelse(buf);
}

/**
 * @brief Recovers from a previous crash by replaying xlog.
 *
 * @post Committed transactions are replayed.
 * @post Log is cleared.
 *
 * @return None.
 */
static void
recover_from_log(void)
{
  read_head();
  install_trans(1); // if committed, copy from xlog to disk
  xlog.lh.n = 0;
  write_head(); // clear the xlog
}

/**
 * @brief Marks the start of a file system system call.
 *
 * Increments the count of in-progress FS system calls.
 * May sleep if xlog is close to full.
 *
 * @post outstanding incremented.
 *
 * @return None.
 */
void
begin_op(void)
{
  acquire(&xlog.lock);
  while(1){
    if(xlog.committing){
      panic("concurrent log operation: missing filesystem API lock");
    } else if(xlog.lh.n + (xlog.outstanding+1)*MAXOPBLOCKS > LOGBLOCKS){
      // this op might exhaust xlog space; wait for commit.
      panic("concurrent log operation: missing filesystem API lock");
    } else {
      xlog.outstanding += 1;
      release(&xlog.lock);
      break;
    }
  }
}

/**
 * @brief Marks the end of a file system system call.
 *
 * Commits the transaction if this was the last outstanding operation.
 *
 * @post outstanding decremented.
 * @post May trigger commit if last operation.
 *
 * @return None.
 *
 * @error Panics if already committing.
 */
void
end_op(void)
{
  int do_commit = 0;

  acquire(&xlog.lock);
  xlog.outstanding -= 1;
  if(xlog.committing)
    panic("xlog.committing");
  if(xlog.outstanding == 0){
    do_commit = 1;
    xlog.committing = 1;
  } else {
    // begin_op() may be waiting for xlog space,
    // and decrementing xlog.outstanding has decreased
    // the amount of reserved space.
    /* API serialization means there are no log waiters. */
  }
  release(&xlog.lock);

  if(do_commit){
    // call commit w/o holding locks, since not allowed
    // to sleep with locks.
    commit();
    acquire(&xlog.lock);
    xlog.committing = 0;
    /* API serialization means there are no log waiters. */
    release(&xlog.lock);
  }
}

/**
 * @brief Copies modified blocks from cache to xlog.
 *
 * @post Blocks copied to xlog area on disk.
 *
 * @return None.
 */
static void
write_log(void)
{
  int tail;

  for (tail = 0; tail < xlog.lh.n; tail++) {
    struct buf *to = bread(xlog.dev, xlog.start+tail+1); // xlog block
    struct buf *from = bread(xlog.dev, xlog.lh.block[tail]); // cache block
    memmove(to->data, from->data, BSIZE);
    bwrite(to);  // write the xlog
    brelse(from);
    brelse(to);
  }
}

/**
 * @brief Commits the current transaction.
 *
 * Writes modified blocks to xlog, commits via header write,
 * installs to final location, then clears xlog.
 *
 * @post Log is cleared after commit.
 *
 * @return None.
 */
static void
commit(void)
{
  if (xlog.lh.n > 0) {
    write_log();     // Write modified blocks from cache to xlog
    write_head();    // Write header to disk -- the real commit
    install_trans(0); // Now install writes to home locations
    xlog.lh.n = 0;
    write_head();    // Erase the transaction from the xlog
  }
}

/**
 * @brief Logs a buffer modification for commit.
 *
 * Caller has modified b->data and is done with the buffer.
 * Record the block number and pin in the cache by increasing refcnt.
 * commit()/write_log() will do the disk write.
 *
 * log_write() replaces bwrite(); a typical use is:
 *   bp = bread(...)
 *   modify bp->data[]
 *   log_write(bp)
 *   brelse(bp)
 *
 * @param b Buffer to xlog.
 *
 * @pre Must be called within a transaction (between begin_op/end_op).
 *
 * @post Block added to xlog if not already present.
 * @post Buffer pinned in cache.
 *
 * @return None.
 *
 * @error Panics if transaction too large or outside transaction.
 */
void
log_write(struct buf *b)
{
  int i;

  acquire(&xlog.lock);
  if (xlog.lh.n >= LOGBLOCKS)
    panic("too big a transaction");
  if (xlog.outstanding < 1)
    panic("log_write outside of trans");

  for (i = 0; i < xlog.lh.n; i++) {
    if (xlog.lh.block[i] == b->blockno)   // xlog absorption
      break;
  }
  xlog.lh.block[i] = b->blockno;
  if (i == xlog.lh.n) {  // Add new block to xlog?
    bpin(b);
    xlog.lh.n++;
  }
  release(&xlog.lock);
}
