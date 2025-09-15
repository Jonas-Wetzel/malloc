/*
 * mm-naive.c - The fastest, least memory-efficient malloc package.
 * 
 * In this naive approach, a block is allocated by simply incrementing
 * the brk pointer.  A block is pure payload. There are no headers or
 * footers.  Blocks are never coalesced or reused. Realloc is
 * implemented directly using mm_malloc and mm_free.
 *
 * NOTE TO STUDENTS: Replace this header comment with your own header
 * comment that gives a high level description of your solution.
 */
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <unistd.h>
#include <string.h>

#include "mm.h"
#include "memlib.h"

/* Basic constants and macros */
#define WSIZE       4       /* Word and header/footer size (bytes) */
#define DSIZE       8       /* Double word size (bytes) */
#define CHUNKSIZE   (1<<8) /* Extend heap by this amount (bytes) */

#define MAX(x, y)   ((x) > (y)? (x) : (y))

/* Pack a size and allocated bit into a word */
#define PACK(size, alloc)   ((size) | (alloc))

/* Read and write a word at address p */
#define GET(p)      (*(unsigned int *)(p))
#define PUT(p, val) (*(unsigned int *)(p) = (val))

/* Read the size and allocated fields from address p */
#define GET_SIZE(p) (GET(p) & ~0x7)
#define GET_ALLOC(p)    (GET(p) & 0x1)

/* Given block ptr bp, compute address of its header and footer */
#define HDRP(bp)    ((char *)(bp) - WSIZE)
#define FTRP(bp)    ((char *)(bp) + GET_SIZE(HDRP(bp)) - DSIZE)

/* Given block ptr bp, compute address of next and previous blocks */
#define NEXT_BLKP(bp)   ((char *)(bp) + GET_SIZE(((char *)(bp) - WSIZE)))
#define PREV_BLKP(bp)   ((char *)(bp) - GET_SIZE(((char *)(bp) - DSIZE)))


static char *heap_listp;

static void *coalesce(void *bp)
{
    printf("\n reached coalesce\n");
    printf("lowest possible pointer is: %p\n", mem_heap_lo());
    printf("highest possible pointer is: %p\n", mem_heap_hi());

    printf("pointer is: %p\n", bp);
    printf("prev block pointer is: %p\n", PREV_BLKP(bp));
    printf("footer pointer of prev block pointer is: %p\n", FTRP(PREV_BLKP(bp)));

    printf("get alloc of footer pointer of prev block pointer is: %d\n", GET_ALLOC(FTRP(PREV_BLKP(bp))));


    size_t prev_alloc = GET_ALLOC(FTRP(PREV_BLKP(bp)));
    printf("got here\n");
    size_t next_alloc = GET_ALLOC(HDRP(NEXT_BLKP(bp)));
    printf("got here 2\n");
    size_t size = GET_SIZE(HDRP(bp));

    if (prev_alloc && next_alloc) {        /* Case 1 */
        return bp;
    }

    else if (prev_alloc && !next_alloc) {  /* Case 2 */
        size += GET_SIZE(HDRP(NEXT_BLKP(bp)));
        PUT(HDRP(bp), PACK(size, 0));
        PUT(FTRP(bp), PACK(size, 0));
    }

    else if (!prev_alloc && next_alloc) {  /* Case 3 */
        size += GET_SIZE(HDRP(PREV_BLKP(bp)));
        PUT(HDRP(PREV_BLKP(bp)), PACK(size, 0));
        PUT(FTRP(bp), PACK(size, 0));
        bp = PREV_BLKP(bp);
    }

    else {                                 /* Case 4 */
        size += GET_SIZE(HDRP(PREV_BLKP(bp))) +
                GET_SIZE(FTRP(NEXT_BLKP(bp)));
        PUT(HDRP(PREV_BLKP(bp)), PACK(size, 0));
        PUT(FTRP(NEXT_BLKP(bp)), PACK(size, 0));
        bp = PREV_BLKP(bp);
    }
    
    return bp;
}


static void *extend_heap(size_t words){
    char *bp;
    size_t size; // how many bytes we want to create exactly

    size = (words % 2) ? (words+1)*WSIZE : words * WSIZE;
    if((long)(bp = mem_sbrk(size)) == -1){
        return NULL;
    }

    //init
    PUT(HDRP(bp), PACK(size,0));
    PUT(FTRP(bp), PACK(size,0));
    PUT(HDRP(NEXT_BLKP(bp)), PACK(0,1)); // new epilogue header

    return coalesce(bp);

}


/* 
 * mm_init - initialize the malloc package.
 */
int mm_init(void)
{
    if ((heap_listp = mem_sbrk(4*WSIZE)) == (void*)-1){
        return -1;
    }

    PUT(heap_listp, 0); // padding
    // next address is divisble by 8
    PUT(heap_listp + (1*WSIZE), PACK(DSIZE, 1)); // prologue header
    PUT(heap_listp + (2*WSIZE), PACK(DSIZE, 1)); // prologue footer
    PUT(heap_listp +(3*WSIZE), PACK(0,1)); // epilogue header
    heap_listp += (2*WSIZE); // heap listp points to prologue footer

    // how many wsize words we want to create
    // wsize is 4 so we want to always make even amout of words so that its 8 aligned
    if(extend_heap(CHUNKSIZE/WSIZE) == NULL){
        return -1;
    }

    return 0;

}

static void place(void *bp, size_t size){
    size_t current_size = GET_SIZE(HDRP(bp));

    // min block size is 16, 8 for header footer, 8 for data
    if((current_size - size) >= 16){
        PUT(HDRP(bp), PACK(size,1));
        PUT(FTRP(bp), PACK(size, 1));

        bp = NEXT_BLKP(bp);
        PUT(HDRP(bp), PACK(current_size-size, 0));
        PUT(FTRP(bp), PACK(current_size-size, 0));
    }
    else{
        // no splitting
        PUT(HDRP(bp), PACK(size, 1));
        PUT(FTRP(bp), PACK(size, 1));
    }

}

static void *find_fit(size_t size){
    void *bp;

    for(bp = (void*)heap_listp; GET_SIZE(HDRP(bp)) > 0; bp = NEXT_BLKP(bp)){
        if(!GET_ALLOC(HDRP(bp)) && (size <= GET_SIZE(HDRP(bp)))){
            return bp;
        }
    }

    return NULL;
}

/* 
 * mm_malloc - Allocate a block by incrementing the brk pointer.
 *     Always allocate a block whose size is a multiple of the alignment.
 */
void *mm_malloc(size_t size)
{

    size_t adjusted_size;
    size_t extend_size;
    void *bp;

    if(size == 0){
        return NULL;
    }

    if(size <= DSIZE){
        adjusted_size = 2*DSIZE;
    }
    else{
        // round up to nearest of multiple of 8
        adjusted_size = DSIZE * ((size + DSIZE + (DSIZE-1)) / DSIZE);
    }

    // find fit
    if((bp = find_fit(adjusted_size)) != NULL){
        place(bp, adjusted_size);
        return bp;
    }

    extend_size = MAX(adjusted_size, CHUNKSIZE);
    if((bp = extend_heap(extend_size/WSIZE)) == NULL){
        return NULL;
    }
    place(bp, adjusted_size);
    return bp;

}

/*
 * mm_free - Freeing a block does nothing.
 */
void mm_free(void *ptr)
{
    size_t size = GET_SIZE(HDRP(ptr));
    PUT(HDRP(ptr), PACK(size,0));
    PUT(FTRP(ptr), PACK(size,0));
    coalesce(ptr);

}

/*
 * mm_realloc - Implemented simply in terms of mm_malloc and mm_free
 */
void *mm_realloc(void *ptr, size_t size)
{
    return NULL;
}