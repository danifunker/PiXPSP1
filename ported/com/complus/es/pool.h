//
// pool.h: the memory pool of the query engine of COM+ Events (queryengine\pool.cpp of the original
// tree): blocks of malloc'ed memory that the parser and a parsed query carve their nodes from, freed
// all at once with the pool.
//
// Reconstructed from es.dll of XP SP1 (76b8b363-76b8b4ce; no tree has the source).
//

#ifndef _POOL_H_
#define _POOL_H_

// A block of the pool (16 bytes, on the COM task allocator; its memory from malloc)
class CPoolBlock
{
public:
    CPoolBlock(ULONG cb, CPoolBlock* pNext);                                         // 76b8b363
    ~CPoolBlock() { free(m_pbBase); }                                                // 76b8b404
    // cb bytes of the block, NULL when it has fewer left
    void* Alloc(ULONG cb);                                                           // 76b8b3a0

    BYTE* m_pbBase;                         // +00 malloc(cb)
    BYTE* m_pbNext;                         // +04 the first free byte
    ULONG m_cbLeft;                         // +08
    CPoolBlock* m_pNext;                    // +0c the block allocated before this one
};

// The pool (8 bytes, inside the object that owns it)
class CPool
{
public:
    CPool(ULONG cbBlock);                                                            // 76b8b3bf
    ~CPool();                                                                        // 76b8b4aa
    // cb bytes rounded up to 8; a new block (of twice cb when cb is more than the block size) when
    // the current one is full; never NULL (fails fast)
    void* Alloc(ULONG cb);                                                           // 76b8b424

private:
    ULONG m_cbBlock;                        // +00 the size of the next block
    CPoolBlock* m_pBlock;                   // +04 the current block, the others chained to it
};

// The nodes of the parser and of a parsed query are allocated with new (pPool): no delete, the pool
// goes as a whole. The binary checks the result for NULL (the operator is nothrow), so does this.
inline void* operator new(size_t cb, CPool* pPool) throw()
{
    return pPool->Alloc((ULONG)cb);
}
inline void operator delete(void*, CPool*) throw()
{
}

#endif // _POOL_H_
