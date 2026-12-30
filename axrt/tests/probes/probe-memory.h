/* Counts the memory that the task of a probe keeps: between kept_start() and
   kept_stop() AllocVec() and FreeVec() of exec go through vectors that count
   the calls of that task. */
#ifndef PROBE_MEMORY_H
#define PROBE_MEMORY_H

#include <aros/libcall.h>
#include <proto/exec.h>

#define VEC_ALLOCVEC 114
#define VEC_FREEVEC 115

static struct Task *kept_task;
static APTR alloc_vec, free_vec;
static int kept;

AROS_LH2(APTR,
		 counted_alloc,
		 AROS_LHA(IPTR, size, D0),
		 AROS_LHA(ULONG, flags, D1),
		 struct ExecBase *,
		 base,
		 VEC_ALLOCVEC,
		 Exec)
{
	AROS_LIBFUNC_INIT
	APTR memory =
		AROS_CALL2(APTR, alloc_vec, AROS_LCA(IPTR, size, D0), AROS_LCA(ULONG, flags, D1), struct ExecBase *, base);

	if (memory && FindTask(NULL) == kept_task)
		kept++;
	return memory;
	AROS_LIBFUNC_EXIT
}

AROS_LH1(void, counted_free, AROS_LHA(APTR, memory, A1), struct ExecBase *, base, VEC_FREEVEC, Exec)
{
	AROS_LIBFUNC_INIT
	if (memory && FindTask(NULL) == kept_task)
		kept--;
	AROS_CALL1NR(void, free_vec, AROS_LCA(APTR, memory, A1), struct ExecBase *, base);
	AROS_LIBFUNC_EXIT
}

static void kept_start(void)
{
	kept = 0;
	kept_task = FindTask(NULL);
	// Other tasks can enter either vector before SetFunction returns.
	alloc_vec = __AROS_GETVECADDR(SysBase, VEC_ALLOCVEC);
	free_vec = __AROS_GETVECADDR(SysBase, VEC_FREEVEC);
	SetFunction(&SysBase->LibNode, -VEC_ALLOCVEC * LIB_VECTSIZE, AROS_SLIB_ENTRY(counted_alloc, Exec, VEC_ALLOCVEC));
	SetFunction(&SysBase->LibNode, -VEC_FREEVEC * LIB_VECTSIZE, AROS_SLIB_ENTRY(counted_free, Exec, VEC_FREEVEC));
}

// kept_stop: the vectors of exec again; the blocks that were not freed
static int kept_stop(void)
{
	SetFunction(&SysBase->LibNode, -VEC_FREEVEC * LIB_VECTSIZE, free_vec);
	SetFunction(&SysBase->LibNode, -VEC_ALLOCVEC * LIB_VECTSIZE, alloc_vec);
	return kept;
}

#endif
