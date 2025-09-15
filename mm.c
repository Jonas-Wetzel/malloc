#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <unistd.h>
#include <string.h>
#include "mm.h"
#include "memlib.h"

#define PUT(ptr, val) (*(long *)(ptr) = (val))
#define PACK(size, alloc) ((size) | (alloc))
#define CHUNK 8192 //8kB
#define ALIGN_TO_8(x) (((x) + 7) & ~7)
#define GET(ptr) (*(long *)ptr)
#define GET_SIZE(ptr) ((GET(ptr)) & (~0x7))
#define GET_ALLOC(ptr) ((GET(ptr) & (0x1)))
#define GET_HEADER_POINTER(data_ptr) (((char *)data_ptr) - 8)
#define GET_FOOTER_POINTER(data_ptr) (((char *)data_ptr) + GET_SIZE((GET_HEADER_POINTER(data_ptr))) - 16)
#define NEXT_BLOCK_DATA_PTR(data_ptr) (((char *)data_ptr) + GET_SIZE(GET_HEADER_POINTER(data_ptr)))
#define PREV_BLOCK_DATA_PTR(data_ptr) (((char *)data_ptr) - GET_SIZE(((char *)data_ptr - 16)))

static char *heap_pointer;

static void *coalesce(void *bp)
{
    // bp points to start of data of a data block
    // or footer if data block is of size 16 bytes

    /*     printf("coalesce called with pointer %p\n", bp);
        printf("highest possible address is: %p\n", mem_heap_hi());
        printf("lowest possible address is: %p\n", heap_pointer); */

    long prev_alloc = GET_ALLOC(GET_HEADER_POINTER(PREV_BLOCK_DATA_PTR(bp)));
    long next_alloc = GET_ALLOC(GET_HEADER_POINTER(NEXT_BLOCK_DATA_PTR(bp)));
    long size_of_block = GET_SIZE(GET_HEADER_POINTER(bp));

    /*     printf("previous block pointer is %p\n", PREV_BLOCK_DATA_PTR(bp));
        long sizeofprevblock = GET_SIZE(((char*)bp - 16));
        printf("size of footer of prev block is: %ld\n", sizeofprevblock);
        void* prevblock = (char*)bp - GET_SIZE((char*)bp - 16);
        printf("prev pointer should be %p\n", prevblock);
        printf("next block pointer is %p\n", NEXT_BLOCK_DATA_PTR(bp)); */

    if (prev_alloc && next_alloc)
    {
        return bp;
    }

    else if (prev_alloc && !next_alloc)
    {
        size_of_block += GET_SIZE(GET_HEADER_POINTER(NEXT_BLOCK_DATA_PTR(bp)));
        PUT(GET_HEADER_POINTER(bp), PACK(size_of_block, 0));
        PUT(GET_FOOTER_POINTER(bp), PACK(size_of_block, 0));
    }

    else if (!prev_alloc && next_alloc)
    {
        size_of_block += GET_SIZE(GET_HEADER_POINTER(PREV_BLOCK_DATA_PTR(bp)));
        PUT(GET_HEADER_POINTER(PREV_BLOCK_DATA_PTR(bp)), PACK(size_of_block, 0));
        PUT(GET_FOOTER_POINTER(PREV_BLOCK_DATA_PTR(bp)), PACK(size_of_block, 0));
        bp = PREV_BLOCK_DATA_PTR(bp);
    }

    // prev block is free and next block is free
    else
    {
        size_of_block += GET_SIZE(GET_HEADER_POINTER(PREV_BLOCK_DATA_PTR(bp))) +
                         GET_SIZE(GET_HEADER_POINTER(NEXT_BLOCK_DATA_PTR(bp)));
        PUT(GET_HEADER_POINTER(PREV_BLOCK_DATA_PTR(bp)), PACK(size_of_block, 0));
        PUT(GET_FOOTER_POINTER(PREV_BLOCK_DATA_PTR(bp)), PACK(size_of_block, 0));
        bp = PREV_BLOCK_DATA_PTR(bp);
    }

    return bp;
}

static void *extend_heap(long bytes)
{
    // printf("extend heap called with: %ld\n", bytes);

    // bytes need to include header and footer
    // it's expected that bytes >= 16 and multiple of 8
    if ((bytes % 8 != 0) || (bytes < 16))
    {
        printf("ERROR: extend_heap called with bad byte size %ld\n", bytes);
        return NULL;
    }
    // points to beginning of data of a block
    char *bp;
    if ((bp = mem_sbrk(bytes)) == (void *)-1)
    {
        printf("critical: extend heap is returning null pointer!\n");
        return NULL;
    }
    // we have new header starting at bp-8 because we can overwrite old epilogue
    PUT(bp - 8, PACK(bytes, 0));
    // footer starts at bp -8 (points to header) + bytes - 8
    // ends at bp - 8 + bytes. Next header begins there
    PUT(bp + bytes - 16, PACK(bytes, 0));
    // set new epilogue
    PUT(bp - 8 + bytes, PACK(0, 1));

    // bp points to start of data of the block
    return coalesce(bp);
}

int mm_init(void)
{
    /*     printf("---------------------------------------\n");
        printf("Initialized successfully!\n"); */

    // set prologue and epilogue
    // prologue = 16 bytes
    // epilogue = 8 bytes

    if ((heap_pointer = mem_sbrk(16 + 8)) == (void *)-1)
    {
        return -1;
    }

    // set header
    PUT(heap_pointer, PACK(16, 1));
    // set footer
    PUT(heap_pointer + 8, PACK(16, 1));
    // set epilogue
    PUT(heap_pointer + 16, PACK(0, 1));
    // set heap pointer to footer of prologue
    heap_pointer += 8;

    // printf("Calling extend heap with 4096 bytes from init!\n");
    if (extend_heap(CHUNK) == NULL)
    {
        return -1;
    }

    return 0;
}

static void place(void *blockptr, long bytes)
{
    // bytes includes header and footer bytes + data bytes
    // bytes need to be 8 aligned and >= 16
    long available_space = GET_SIZE(GET_HEADER_POINTER(blockptr));
    if (available_space < bytes)
    {
        printf("Something went wrong in place, received bad block ptr\n");
        printf("received bad pointer from find fit\n");
        abort();
    }

    // either fits exactly or
    // not worth to split because we could only get header and footer thats why we use all available space
    else if (available_space <= bytes + 16)
    {
        PUT(GET_HEADER_POINTER(blockptr), PACK(available_space, 1));
        PUT(GET_FOOTER_POINTER(blockptr), PACK(available_space, 1));
    }

    // we can split with at least one 8 byte data block (+ 16 byte for header and footer)
    else if (available_space >= bytes + 24)
    {
        long split_size = available_space - bytes;
        PUT(GET_HEADER_POINTER(blockptr), PACK(bytes, 1));
        PUT(GET_FOOTER_POINTER(blockptr), PACK(bytes, 1));

        // make new split block
        PUT(GET_HEADER_POINTER(NEXT_BLOCK_DATA_PTR(blockptr)), PACK(split_size, 0));
        PUT(GET_FOOTER_POINTER(NEXT_BLOCK_DATA_PTR(blockptr)), PACK(split_size, 0));
    }

    else
    {
        printf("somethinf went wrong in place\n");
        abort();
    }
}

static void *find_fit(long bytes)
{
    void *block_ptr;
    for (block_ptr = (void *)heap_pointer; GET_SIZE(GET_HEADER_POINTER(block_ptr)) > 0; block_ptr = NEXT_BLOCK_DATA_PTR(block_ptr))
    {
        if (!GET_ALLOC(GET_HEADER_POINTER(block_ptr)) && (bytes <= GET_SIZE(GET_HEADER_POINTER(block_ptr))))
        {
            return block_ptr;
        }
    }
    // couldn't find block that can fit bytes
    return NULL;
}

void *mm_malloc(size_t bytes)
{

    if (bytes == 0)
    {
        return NULL;
    }

    // make bytes multiple of 8 and then add 16 bytes for header and footer
    long aligned_bytes = ALIGN_TO_8(bytes) + 16;
    void *blockptr;

    // find fit
    if ((blockptr = find_fit(aligned_bytes)) != NULL)
    {
        place(blockptr, aligned_bytes);
        return blockptr;
    }

    long extend_to_size = aligned_bytes >= CHUNK ? aligned_bytes : CHUNK;
    // printf("calling extend heap from malloc with: %ld\n", extend_to_size);
    if ((blockptr = extend_heap(extend_to_size)) == NULL)
    {
        printf("couldn't extend heap in malloc(), malloc is returning NULL pointer!\n");
        return NULL;
    }

    place(blockptr, aligned_bytes);
    return blockptr;
}

// ptr points to data start
void mm_free(void *ptr)
{
    if (ptr == NULL)
    {
        printf("ERROR: free called on null pointer\n");
        abort();
    }
    long size = GET_SIZE(GET_HEADER_POINTER(ptr));
    PUT(GET_HEADER_POINTER(ptr), PACK(size, 0));
    PUT(GET_FOOTER_POINTER(ptr), PACK(size, 0));
    coalesce(ptr);
    return;
}

// ptr points to beginning of data
// bytes is just how much data we want, not including header + footer!
void *mm_realloc(void *ptr, size_t bytes)
{

    // if ptr is null just do malloc
    if (ptr == NULL)
    {
        return mm_malloc(bytes);
    }
    // if ptr != NULL and bytes is 0. the area is freed
    else if (bytes == 0)
    {
        mm_free(ptr);
        return NULL;
    }

    long old_size = GET_SIZE(GET_HEADER_POINTER(ptr));
    long new_size = ALIGN_TO_8(bytes) + 16;

    if (new_size <= old_size)
    {
        // place splits the block if oldsize - newsize >= 24, i.e., there is space for 8 byte data at least
        place(ptr, new_size);
        return ptr;
    }

    else
    {
        // get new block with bytes size
        void *block_ptr = mm_malloc(bytes);
        // realloc needs to preserve the data, i.e., copy it to new address where this is more space
        // contents of the block are unchanged up to the shorter of the new and old sizes.
        memcpy(block_ptr, ptr, (old_size - 16));
        mm_free(ptr);
        return block_ptr;
    }
}