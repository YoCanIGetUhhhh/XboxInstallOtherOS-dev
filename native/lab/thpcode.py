# thpcode.py : analysis only: big pages for the code buffer (UWP_THP=1) or not
import sys,os
os.chdir(sys.argv[1])
def rep(p,a,b,n=1):
    s=open(p).read(); assert s.count(a)==n,(p,a,s.count(a)); open(p,'w').write(s.replace(a,b))
rep('tcg/region.c','    qemu_madvise(region.start_aligned, region.total_size, QEMU_MADV_HUGEPAGE);\n','    qemu_madvise(region.start_aligned, region.total_size, getenv("UWP_THP") && atoi(getenv("UWP_THP")) ? QEMU_MADV_HUGEPAGE : 15);\n')
rep('system/physmem.c','        qemu_madvise(new_block->host, new_block->max_length, QEMU_MADV_HUGEPAGE);\n','')
