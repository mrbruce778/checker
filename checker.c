#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <stdbool.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>

#define BLOCK_SIZE 4096
#define INODE_SIZE 256
#define TOTAL_BLOCKS 64
#define INODE_COUNT 80
#define MAGIC_NUMBER 0xD34D

typedef struct {
    uint16_t magic;
    uint32_t block_size;
    uint32_t total_blocks;
    uint32_t inode_bitmap;
    uint32_t data_bitmap;
    uint32_t inode_table_start;
    uint32_t data_block_start;
    uint32_t inode_size;
    uint32_t inode_count;
    uint8_t reserved[4058];
} superblock_t;

typedef struct {
    uint32_t mode;
    uint32_t uid;
    uint32_t gid;
    uint32_t size;
    uint32_t atime;
    uint32_t ctime;
    uint32_t mtime;
    uint32_t dtime;
    uint32_t link_count;
    uint32_t blocks_count;
    uint32_t direct_ptr;
    uint32_t single_indirect;
    uint32_t double_indirect;
    uint32_t triple_indirect;
    uint8_t reserved[156];
} inode_t;

superblock_t superblock;
uint8_t inode_bitmap[BLOCK_SIZE];
uint8_t data_bitmap[BLOCK_SIZE];
inode_t inodes[INODE_COUNT];
int fs_image_fd;

bool is_bit_set(uint8_t *bitmap, int index) {
    int byte_index = index / 8;
    int bit_index = index % 8;
    return (bitmap[byte_index] & (1 << bit_index)) != 0;
}

void set_bit(uint8_t *bitmap, int index) {
    int byte_index = index / 8;
    int bit_index = index % 8;
    bitmap[byte_index] |= (1 << bit_index);
}

void clear_bit(uint8_t *bitmap, int index) {
    int byte_index = index / 8;
    int bit_index = index % 8;
    bitmap[byte_index] &= ~(1 << bit_index);
}

int read_block(int block_num, void *buffer) {
    if (lseek(fs_image_fd, block_num * BLOCK_SIZE, SEEK_SET) < 0) {
        perror("lseek error");
        return -1;
    }
    if (read(fs_image_fd, buffer, BLOCK_SIZE) != BLOCK_SIZE) {
        perror("read error");
        return -1;
    }
    return 0;
}

int write_block(int block_num, void *buffer) {
    if (lseek(fs_image_fd, block_num * BLOCK_SIZE, SEEK_SET) < 0) {
        perror("lseek error");
        return -1;
    }
    if (write(fs_image_fd, buffer, BLOCK_SIZE) != BLOCK_SIZE) {
        perror("write error");
        return -1;
    }
    return 0;
}

int load_fs_metadata() {
    if (read_block(0, &superblock) < 0) return -1;
    if (read_block(1, inode_bitmap) < 0) return -1;
    if (read_block(2, data_bitmap) < 0) return -1;

    for (int i = 0; i < INODE_COUNT; i++) {
        int block_num = 3 + (i * INODE_SIZE) / BLOCK_SIZE;
        int offset = (i * INODE_SIZE) % BLOCK_SIZE;
        uint8_t block_buffer[BLOCK_SIZE];
        if (read_block(block_num, block_buffer) < 0) return -1;
        memcpy(&inodes[i], block_buffer + offset, INODE_SIZE);
    }
    return 0;
}

int write_fs_metadata() {
    if (write_block(0, &superblock) < 0) return -1;
    if (write_block(1, inode_bitmap) < 0) return -1;
    if (write_block(2, data_bitmap) < 0) return -1;

    for (int i = 0; i < INODE_COUNT; i++) {
        int block_num = 3 + (i * INODE_SIZE) / BLOCK_SIZE;
        int offset = (i * INODE_SIZE) % BLOCK_SIZE;
        uint8_t block_buffer[BLOCK_SIZE];
        if (read_block(block_num, block_buffer) < 0) return -1;
        memcpy(block_buffer + offset, &inodes[i], INODE_SIZE);
        if (write_block(block_num, block_buffer) < 0) return -1;
    }
    return 0;
}

/* Function declarations */
int check_superblock();
int check_data_bitmap_consistency();
int check_inode_bitmap_consistency();
int check_duplicate_blocks();
int check_bad_blocks();

int main(int argc, char *argv[]) {
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <filesystem_image>\n", argv[0]);
        return 1;
    }

    fs_image_fd = open(argv[1], O_RDWR);
    if (fs_image_fd < 0) {
        perror("Error opening file system image");
        return 1;
    }

    if (load_fs_metadata() < 0) {
        fprintf(stderr, "Error loading file system metadata\n");
        close(fs_image_fd);
        return 1;
    }

    int errors = 0;

    printf("Starting file system consistency check...\n");
    printf("\n1. Checking superblock... ");
    errors += check_superblock();

    printf("\n2. Checking data bitmap consistency... ");
    errors += check_data_bitmap_consistency();

    printf("\n3. Checking inode bitmap consistency... ");
    errors += check_inode_bitmap_consistency();

    printf("\n4. Checking for duplicate blocks... ");
    errors += check_duplicate_blocks();

    printf("\n5. Checking for bad blocks... ");
    errors += check_bad_blocks();

    if (errors > 0) {
        printf("\n\nTotal errors found: %d\n", errors);
        printf("Writing corrected metadata to file system image...\n");
        if (write_fs_metadata() < 0) {
            fprintf(stderr, "Error writing corrected metadata\n");
        } else {
            printf("File system image has been corrected.\n");
        }
    } else {
        printf("\n\nNo errors found in the file system.\n");
    }

    close(fs_image_fd);
    return 0;
}

/* ================= Consistency Checkers ================= */

int check_superblock() {
    int errors = 0;

    if (superblock.magic != MAGIC_NUMBER) {
        printf("ERROR: Invalid magic number (0x%x), fixing...\n", superblock.magic);
        superblock.magic = MAGIC_NUMBER;
        errors++;
    }
    if (superblock.block_size != BLOCK_SIZE) {
        printf("ERROR: Invalid block size (%u), fixing...\n", superblock.block_size);
        superblock.block_size = BLOCK_SIZE;
        errors++;
    }
    if (superblock.total_blocks != TOTAL_BLOCKS) {
        printf("ERROR: Invalid total blocks (%u), fixing...\n", superblock.total_blocks);
        superblock.total_blocks = TOTAL_BLOCKS;
        errors++;
    }
    if (superblock.inode_bitmap != 1) {
        printf("ERROR: Invalid inode bitmap block (%u), fixing...\n", superblock.inode_bitmap);
        superblock.inode_bitmap = 1;
        errors++;
    }
    if (superblock.data_bitmap != 2) {
        printf("ERROR: Invalid data bitmap block (%u), fixing...\n", superblock.data_bitmap);
        superblock.data_bitmap = 2;
        errors++;
    }
    if (superblock.inode_table_start != 3) {
        printf("ERROR: Invalid inode table start (%u), fixing...\n", superblock.inode_table_start);
        superblock.inode_table_start = 3;
        errors++;
    }
    if (superblock.data_block_start != 8) {
        printf("ERROR: Invalid data block start (%u), fixing...\n", superblock.data_block_start);
        superblock.data_block_start = 8;
        errors++;
    }
    if (superblock.inode_size != INODE_SIZE) {
        printf("ERROR: Invalid inode size (%u), fixing...\n", superblock.inode_size);
        superblock.inode_size = INODE_SIZE;
        errors++;
    }
    if (superblock.inode_count != INODE_COUNT) {
        printf("ERROR: Invalid inode count (%u), fixing...\n", superblock.inode_count);
        superblock.inode_count = INODE_COUNT;
        errors++;
    }

    if (errors == 0) printf("OK\n");
    return errors;
}

int check_data_bitmap_consistency() {
    int errors = 0;
    bool actual_data_bitmap[TOTAL_BLOCKS];
    memset(actual_data_bitmap, 0, sizeof(actual_data_bitmap));

    for (int i = 0; i < 8; i++) actual_data_bitmap[i] = true;

    for (int i = 0; i < INODE_COUNT; i++) {
        if (inodes[i].link_count == 0 || inodes[i].dtime != 0) continue;

        if (inodes[i].direct_ptr != 0 &&
            inodes[i].direct_ptr >= superblock.data_block_start &&
            inodes[i].direct_ptr < superblock.total_blocks)
            actual_data_bitmap[inodes[i].direct_ptr] = true;

        if (inodes[i].single_indirect != 0 &&
            inodes[i].single_indirect >= superblock.data_block_start &&
            inodes[i].single_indirect < superblock.total_blocks) {
            actual_data_bitmap[inodes[i].single_indirect] = true;

            uint32_t indirect_block[BLOCK_SIZE / sizeof(uint32_t)];
            if (read_block(inodes[i].single_indirect, indirect_block) == 0) {
                for (int j = 0; j < BLOCK_SIZE / sizeof(uint32_t); j++) {
                    if (indirect_block[j] != 0 &&
                        indirect_block[j] >= superblock.data_block_start &&
                        indirect_block[j] < superblock.total_blocks)
                        actual_data_bitmap[indirect_block[j]] = true;
                }
            }
        }
    }

    for (int i = superblock.data_block_start; i < superblock.total_blocks; i++) {
        bool bitmap_used = is_bit_set(data_bitmap, i - superblock.data_block_start);
        bool actually_used = actual_data_bitmap[i];

        if (bitmap_used && !actually_used) {
            printf("ERROR: Block %d marked used but not referenced\n", i);
            clear_bit(data_bitmap, i - superblock.data_block_start);
            errors++;
        } else if (!bitmap_used && actually_used) {
            printf("ERROR: Block %d referenced but not marked used\n", i);
            set_bit(data_bitmap, i - superblock.data_block_start);
            errors++;
        }
    }

    if (errors == 0) printf("OK\n");
    return errors;
}

int check_inode_bitmap_consistency() {
    int errors = 0;
    for (int i = 0; i < INODE_COUNT; i++) {
        bool bitmap_used = is_bit_set(inode_bitmap, i);
        bool valid_inode = (inodes[i].link_count > 0 && inodes[i].dtime == 0);

        if (bitmap_used && !valid_inode) {
            printf("ERROR: Inode %d marked used but invalid\n", i);
            clear_bit(inode_bitmap, i);
            errors++;
        } else if (!bitmap_used && valid_inode) {
            printf("ERROR: Inode %d valid but not marked used\n", i);
            set_bit(inode_bitmap, i);
            errors++;
        }
    }
    if (errors == 0) printf("OK\n");
    return errors;
}

int check_duplicate_blocks() {
    int errors = 0;
    int block_refs[TOTAL_BLOCKS] = {0};
    int block_owner[TOTAL_BLOCKS];
    for (int i = 0; i < TOTAL_BLOCKS; i++) block_owner[i] = -1;

    for (int i = 0; i < INODE_COUNT; i++) {
        if (inodes[i].link_count == 0 || inodes[i].dtime != 0) continue;

        if (inodes[i].direct_ptr != 0 && inodes[i].direct_ptr < superblock.total_blocks) {
            block_refs[inodes[i].direct_ptr]++;
            if (block_refs[inodes[i].direct_ptr] == 1)
                block_owner[inodes[i].direct_ptr] = i;
        }

        if (inodes[i].single_indirect != 0 && inodes[i].single_indirect < superblock.total_blocks) {
            block_refs[inodes[i].single_indirect]++;
            if (block_refs[inodes[i].single_indirect] == 1)
                block_owner[inodes[i].single_indirect] = i;

            uint32_t indirect_block[BLOCK_SIZE / sizeof(uint32_t)];
            if (read_block(inodes[i].single_indirect, indirect_block) == 0) {
                for (int j = 0; j < BLOCK_SIZE / sizeof(uint32_t); j++) {
                    if (indirect_block[j] != 0 && indirect_block[j] < superblock.total_blocks) {
                        block_refs[indirect_block[j]]++;
                        if (block_refs[indirect_block[j]] == 1)
                            block_owner[indirect_block[j]] = i;
                    }
                }
            }
        }
    }

    for (int i = superblock.data_block_start; i < superblock.total_blocks; i++) {
        if (block_refs[i] > 1) {
            printf("ERROR: Block %d referenced by multiple inodes\n", i);
            for (int j = 0; j < INODE_COUNT; j++) {
                if (j != block_owner[i] && inodes[j].link_count > 0 && inodes[j].dtime == 0) {
                    if (inodes[j].direct_ptr == i) {
                        inodes[j].direct_ptr = 0;
                        printf("  - Cleared reference from inode %d (direct)\n", j);
                    }
                    if (inodes[j].single_indirect == i) {
                        inodes[j].single_indirect = 0;
                        printf("  - Cleared reference from inode %d (indirect)\n", j);
                    }
                }
            }
            errors++;
        }
    }

    if (errors == 0) printf("OK\n");
    return errors;
}

int check_bad_blocks() {
    int errors = 0;
    for (int i = 0; i < INODE_COUNT; i++) {
        if (inodes[i].link_count == 0 || inodes[i].dtime != 0) continue;

        if (inodes[i].direct_ptr != 0 &&
            (inodes[i].direct_ptr < superblock.data_block_start ||
             inodes[i].direct_ptr >= superblock.total_blocks)) {
            printf("ERROR: Inode %d has bad direct block %u\n", i, inodes[i].direct_ptr);
            inodes[i].direct_ptr = 0;
            errors++;
        }

        if (inodes[i].single_indirect != 0 &&
            (inodes[i].single_indirect < superblock.data_block_start ||
             inodes[i].single_indirect >= superblock.total_blocks)) {
            printf("ERROR: Inode %d has bad single indirect %u\n", i, inodes[i].single_indirect);
            inodes[i].single_indirect = 0;
            errors++;
        } else if (inodes[i].single_indirect != 0) {
            uint32_t indirect_block[BLOCK_SIZE / sizeof(uint32_t)];
            bool modified = false;
            if (read_block(inodes[i].single_indirect, indirect_block) == 0) {
                for (int j = 0; j < BLOCK_SIZE / sizeof(uint32_t); j++) {
                    if (indirect_block[j] != 0 &&
                        (indirect_block[j] < superblock.data_block_start ||
                         indirect_block[j] >= superblock.total_blocks)) {
                        printf("ERROR: Inode %d has bad pointer %u in indirect block\n",
                               i, indirect_block[j]);
                        indirect_block[j] = 0;
                        modified = true;
                        errors++;
                    }
                }
                if (modified) write_block(inodes[i].single_indirect, indirect_block);
            }
        }
    }
    if (errors == 0) printf("OK\n");
    return errors;
}
