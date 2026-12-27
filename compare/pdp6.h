/* Just enough of aap's pdp6.h to compile his dis340.c by itself. */
typedef u64 Word;
typedef u32 Hword;
#define RT 0777777ULL
#define LT 0777777000000ULL
#define FW 0777777777777ULL
#define FBIT(n) (1ULL << (35 - (n)))
#define F24 FBIT(24)
#define F25 FBIT(25)
#define F26 FBIT(26)
#define F27 FBIT(27)
#define F28 FBIT(28)
#define F29 FBIT(29)

typedef struct PDP6 { Word iob; } PDP6;
typedef struct Dis340 Dis340;
typedef struct IOdev IOdev;
struct IOdev {
    int req;
    int num;
    void *dev;
    void (*handle)(PDP6 *, IOdev *, int);
    void (*cycle)(PDP6 *, IOdev *, int);
};
enum { IOB_RESET, IOB_CONO_CLR, IOB_CONO_SET, IOB_DATAO_CLR,
       IOB_DATAO_SET, IOB_STATUS, IOB_DATAI };

static u64 simtime;
static void setreq(PDP6 *p, IOdev *d, int r) { (void)p; (void)d; (void)r; }
static void installdev(PDP6 *p, IOdev *d) { (void)p; (void)d; }
