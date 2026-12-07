/* libc interfaces used by the game and SDL that the native title cannot import. */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <signal.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <SDL3/SDL_stdinc.h>

#include "ps5_native_sce.h"

void ps5_native_heap_enable( void );

/* The PS5 kernel exports getdents to titles through libkernel. */
extern int getdents( int fd, char * buffer, int size );

int __wrap_stat( const char * path, struct stat * info )
{
    int fd = open( path, O_RDONLY );
    if ( fd < 0 )
        return -1;

    int result = fstat( fd, info );
    int saved_errno = errno;
    close( fd );
    if ( result < 0 )
        errno = saved_errno;
    return result;
}

_Noreturn void __wrap__exit( int status )
{
    (void) status;
    sceSystemServiceLoadExec( "exit", NULL );
    for ( ;; )
        sceKernelUsleep( 1000000 );
}

_Noreturn void __wrap_exit( int status )
{
    fflush( NULL );
    __wrap__exit( status );
}

_Noreturn void __wrap__Exit( int status )
{
    __wrap__exit( status );
}

pid_t vfork( void )
{
    errno = ENOSYS;
    return -1;
}

pid_t setsid( void )
{
    errno = ENOSYS;
    return -1;
}

/* The title kernel refuses access() with EPERM. open() and stat() still work. */
int __real_access( const char * path, int mode );

int __wrap_access( const char * path, int mode )
{
    int result = __real_access( path, mode );
    int fd;

    if ( result == 0 || errno != EPERM )
        return result;

    fd = open( path, ( mode & W_OK ) ? O_RDWR : O_RDONLY );
    if ( fd < 0 )
        fd = open( path, O_RDONLY | O_DIRECTORY );
    if ( fd < 0 )
        return -1;
    close( fd );
    return 0;
}

/* SDL's PS5 video driver calls these during SDL_Init. In a native title
   sceKeyboardInit faults inside libSceKeyboard, and the IME module is not
   loaded, so its slots stay null. Report no keyboard and no dialog. */
int sceKeyboardInit( void )
{
    return -1;
}

int sceKeyboardOpen( int user_id, int type, int index, void * options )
{
    (void) user_id;
    (void) type;
    (void) index;
    (void) options;
    return -1;
}

int sceKeyboardReadState( int handle, void * state )
{
    (void) handle;
    (void) state;
    return -1;
}

int sceKeyboardClose( int handle )
{
    (void) handle;
    return 0;
}

int sceImeDialogInit( const void * param, void * reserved )
{
    (void) param;
    (void) reserved;
    return -1;
}

int sceImeDialogGetResult( void * result )
{
    (void) result;
    return -1;
}

int sceImeDialogTerm( void )
{
    return 0;
}

int sceImeDialogGetStatus( void )
{
    return 0;
}

int setenv( const char * name, const char * value, int overwrite )
{
    (void) name;
    (void) value;
    (void) overwrite;
    return 0;
}

int unsetenv( const char * name )
{
    (void) name;
    return 0;
}

typedef struct
{
    int fd;
    size_t offset;
    size_t used;
    _Alignas(struct dirent) char data[8192];
} NativeDirectory;

DIR * opendir( const char * path )
{
    int fd = open( path, O_RDONLY | O_DIRECTORY );
    if ( fd < 0 )
        return NULL;

    NativeDirectory * dir = calloc( 1, sizeof( *dir ) );
    if ( !dir )
    {
        close( fd );
        errno = ENOMEM;
        return NULL;
    }
    dir->fd = fd;
    return (DIR *) dir;
}

struct dirent * readdir( DIR * stream )
{
    NativeDirectory * dir = (NativeDirectory *) stream;
    const size_t header = offsetof( struct dirent, d_name );

    if ( dir->offset == dir->used )
    {
        int count = getdents( dir->fd, dir->data, sizeof( dir->data ) );
        if ( count <= 0 )
            return NULL;
        dir->used = count;
        dir->offset = 0;
    }

    size_t available = dir->used - dir->offset;
    struct dirent * entry = (struct dirent *) (dir->data + dir->offset);
    if ( available <= header || entry->d_reclen > available ||
         entry->d_reclen <= header + (size_t) entry->d_namlen )
    {
        dir->offset = dir->used;
        errno = EIO;
        return NULL;
    }

    dir->offset += entry->d_reclen;
    return entry;
}

int closedir( DIR * stream )
{
    NativeDirectory * dir = (NativeDirectory *) stream;
    int result = close( dir->fd );
    free( dir );
    return result;
}

/* The title's libc has no getcwd. Walk parent entries without changing cwd. */
static int ps5_native_prepend_dir( const char * parent, const struct stat * child,
    char * path, size_t * start )
{
    DIR * dir = opendir( parent );
    if ( !dir )
        return -1;

    struct dirent * entry;
    char candidate[PATH_MAX];
    while ( (entry = readdir( dir )) )
    {
        if ( entry->d_type == DT_LNK || !strcmp( entry->d_name, "." ) ||
             !strcmp( entry->d_name, ".." ) )
            continue;

        int length = snprintf( candidate, sizeof( candidate ), "%s/%s", parent, entry->d_name );
        struct stat info;
        if ( length < 0 || (size_t) length >= sizeof( candidate ) ||
             stat( candidate, &info ) != 0 || info.st_dev != child->st_dev ||
             info.st_ino != child->st_ino )
            continue;

        size_t name_length = entry->d_namlen;
        if ( name_length + 1 > *start )
        {
            closedir( dir );
            errno = ERANGE;
            return -1;
        }
        *start -= name_length + 1;
        path[*start] = '/';
        memcpy( path + *start + 1, entry->d_name, name_length );
        closedir( dir );
        return 0;
    }

    closedir( dir );
    errno = ENOENT;
    return -1;
}

char * getcwd( char * buffer, size_t size )
{
    char parent[PATH_MAX] = ".";
    char path[PATH_MAX];
    size_t start = sizeof( path ) - 1;
    path[start] = '\0';

    struct stat child;
    if ( stat( ".", &child ) != 0 )
        return NULL;

    for ( size_t depth = 1; ; depth += 3 )
    {
        if ( depth + sizeof( "/.." ) > sizeof( parent ) )
        {
            errno = ERANGE;
            return NULL;
        }
        memcpy( parent + depth, "/..", sizeof( "/.." ) );
        struct stat ancestor;
        if ( stat( parent, &ancestor ) != 0 )
            return NULL;
        if ( child.st_dev == ancestor.st_dev && child.st_ino == ancestor.st_ino )
            break;
        if ( ps5_native_prepend_dir( parent, &child, path, &start ) != 0 )
            return NULL;
        child = ancestor;
    }

    if ( start == sizeof( path ) - 1 )
        path[--start] = '/';
    size_t length = sizeof( path ) - start;
    if ( !buffer && !size )
        size = length;
    if ( size < length )
    {
        errno = ERANGE;
        return NULL;
    }
    if ( !buffer && !(buffer = malloc( size )) )
        return NULL;
    memcpy( buffer, path + start, length );
    return buffer;
}

char * getenv( const char * name )
{
    /* SDL_getenv_unsafe calls getenv once the libc environment is enabled.
       Calling it back never returns. A native title has no process environment;
       SDL keeps its own table, and this also avoids the DynAPI lock. */
    (void) name;
    return NULL;
}

/* SDL falls back when Unix path and saved-user/group probes are unavailable. */
ssize_t readlink( const char * path, char * buffer, size_t size )
{
    (void) path;
    (void) buffer;
    (void) size;
    errno = ENOSYS;
    return -1;
}

int getresuid( uid_t * real, uid_t * effective, uid_t * saved )
{
    (void) real;
    (void) effective;
    (void) saved;
    errno = ENOSYS;
    return -1;
}

int getresgid( gid_t * real, gid_t * effective, gid_t * saved )
{
    (void) real;
    (void) effective;
    (void) saved;
    errno = ENOSYS;
    return -1;
}

FILE * __stdinp;
FILE * __stdoutp;
FILE * __stderrp;

/* Same shape as BennuGD64 ps5_log.c: a file the FTP client can read, with
   stdout and stderr pointed at it. /download0 is the title scratch area. */
static int ps5_log_fd = -1;
static volatile sig_atomic_t ps5_log_handling_signal;

void ps5_log_write( const char * message )
{
    if ( !message )
        return;
    sceKernelDebugOutText( 0, message );
    sceKernelDebugOutText( 0, "\n" );
    if ( ps5_log_fd < 0 )
        return;
    /* Bennu's native logger does not fsync. A stuck fsync would freeze the title on this line. */
    write( ps5_log_fd, message, strlen( message ) );
    write( ps5_log_fd, "\n", 1 );
}

static void ps5_trace_done( const char * name, int result )
{
    char line[ 96 ];
    char digits[ 12 ];
    size_t length = 0;
    size_t at = 0;
    unsigned int value = result < 0 ? ( unsigned int )( -result ) : ( unsigned int ) result;

    while ( name[ length ] && length + 1 < sizeof( line ) )
    {
        line[ length ] = name[ length ];
        length++;
    }
    if ( length + 2 < sizeof( line ) )
        line[ length++ ] = ' ';
    if ( result < 0 && length + 1 < sizeof( line ) )
        line[ length++ ] = '-';
    do
    {
        digits[ at++ ] = ( char )( '0' + value % 10 );
        value /= 10;
    }
    while ( value && at < sizeof( digits ) );
    while ( at && length + 1 < sizeof( line ) )
        line[ length++ ] = digits[ --at ];
    line[ length ] = '\0';
    ps5_log_write( line );
}

int __real_pthread_mutex_init( pthread_mutex_t * mutex, const pthread_mutexattr_t * attr );
int __real_pthread_mutex_lock( pthread_mutex_t * mutex );
int __real_pthread_mutex_unlock( pthread_mutex_t * mutex );
int __real_pthread_mutex_trylock( pthread_mutex_t * mutex );
int __real_pthread_mutex_destroy( pthread_mutex_t * mutex );

/* SDL nests locks on the same mutex. A normal libkernel mutex never returns
   from that second lock, so every mutex created here counts its owner. */
typedef struct Ps5Mutex
{
    pthread_mutex_t base;
    pthread_t owner;
    int count;
} Ps5Mutex;

static int ps5_after_foreground;

static int ps5_mutex_trace( const char * name )
{
    static int traces = 0;
    int trace = ps5_after_foreground && traces < 4;

    if ( !trace )
        return 0;
    traces++;
    ps5_log_write( name );
    return 1;
}
int __real_sceSystemServiceHideSplashScreen( void );

/* The second SDL properties insert does not return from pthread_rwlock_wrlock.
   These tables only need exclusive access, so a recursive mutex stands in. */
typedef struct Ps5RwLock
{
    pthread_mutex_t mutex;
} Ps5RwLock;

int __wrap_pthread_rwlock_init( pthread_rwlock_t * rwlock, const pthread_rwlockattr_t * attr )
{
    Ps5RwLock * lock;
    pthread_mutexattr_t mutex_attr;
    int result;
    static int announced = 0;

    (void) attr;
    if ( !rwlock )
        return EINVAL;
    lock = calloc( 1, sizeof( *lock ) );
    if ( !lock )
        return ENOMEM;
    pthread_mutexattr_init( &mutex_attr );
    pthread_mutexattr_settype( &mutex_attr, PTHREAD_MUTEX_RECURSIVE );
    result = __real_pthread_mutex_init( &lock->mutex, &mutex_attr );
    pthread_mutexattr_destroy( &mutex_attr );
    if ( result != 0 )
    {
        free( lock );
        return result;
    }
    *rwlock = (pthread_rwlock_t) lock;
    if ( !announced )
    {
        announced = 1;
        ps5_log_write( "hamoopi: rwlock" );
    }
    return 0;
}

int __wrap_pthread_rwlock_destroy( pthread_rwlock_t * rwlock )
{
    Ps5RwLock * lock;
    int result;

    if ( !rwlock || !*rwlock )
        return EINVAL;
    lock = (Ps5RwLock *) *rwlock;
    result = __real_pthread_mutex_destroy( &lock->mutex );
    free( lock );
    *rwlock = NULL;
    return result;
}

int __wrap_pthread_rwlock_wrlock( pthread_rwlock_t * rwlock )
{
    Ps5RwLock * lock;
    int result;
    int trace;
    static int traces = 0;

    if ( !rwlock || !*rwlock )
        return EINVAL;
    lock = (Ps5RwLock *) *rwlock;
    trace = traces < 2;
    if ( trace )
    {
        traces++;
        ps5_log_write( "hamoopi: rwlock wr" );
    }
    result = __real_pthread_mutex_lock( &lock->mutex );
    if ( trace )
        ps5_trace_done( "hamoopi: rwlock wr", result );
    return result;
}

int __wrap_pthread_rwlock_rdlock( pthread_rwlock_t * rwlock )
{
    Ps5RwLock * lock;

    if ( !rwlock || !*rwlock )
        return EINVAL;
    lock = (Ps5RwLock *) *rwlock;
    return __real_pthread_mutex_lock( &lock->mutex );
}

int __wrap_pthread_rwlock_trywrlock( pthread_rwlock_t * rwlock )
{
    Ps5RwLock * lock;

    if ( !rwlock || !*rwlock )
        return EINVAL;
    lock = (Ps5RwLock *) *rwlock;
    return __real_pthread_mutex_trylock( &lock->mutex );
}

int __wrap_pthread_rwlock_tryrdlock( pthread_rwlock_t * rwlock )
{
    return __wrap_pthread_rwlock_trywrlock( rwlock );
}

int __wrap_pthread_rwlock_unlock( pthread_rwlock_t * rwlock )
{
    Ps5RwLock * lock;

    if ( !rwlock || !*rwlock )
        return EINVAL;
    lock = (Ps5RwLock *) *rwlock;
    return __real_pthread_mutex_unlock( &lock->mutex );
}

int __real_sceUserServiceGetLoginUserIdList( int * user_ids );
int __real_scePadSetVibrationMode( int handle, int mode );
int __real_scePadReadState( int handle, void * data );
int __real_sceVideoOutOpen( int user, int bus, int index, const void * param );
int __real_sceKernelAllocateMainDirectMemory( size_t len, size_t alignment, int type, intptr_t * phys );
int __real_sceKernelMapDirectMemory( void ** addr, size_t len, int prot, int flags, intptr_t phys, size_t alignment );
int __real_sceKernelCreateEqueue( void * queue, const char * name );
int __real_sceVideoOutAddFlipEvent( void * queue, int handle, void * arg );
int __real_sceVideoOutSetFlipRate( int handle, int rate );
int __real_sceVideoOutRegisterBuffers2( int handle, int set, int start, void * buffers, int count, void * attr, int option, void * arg );
int __real_sceUserServiceInitialize( void * params );
int __real_sceUserServiceGetForegroundUser( int * user_id );
int __real_scePadInit( void );
int __real_scePadOpen( int user_id, int type, int index, void * param );

int __wrap_pthread_mutex_init( pthread_mutex_t * mutex, const pthread_mutexattr_t * attr )
{
    Ps5Mutex * object;
    int result;

    (void) attr;
    ps5_log_write( "hamoopi: pthread_mutex_init" );
    if ( !mutex )
        return EINVAL;
    object = calloc( 1, sizeof( *object ) );
    if ( !object )
        return ENOMEM;
    result = __real_pthread_mutex_init( &object->base, NULL );
    if ( result != 0 )
    {
        free( object );
        ps5_trace_done( "hamoopi: pthread_mutex_init", result );
        return result;
    }
    *mutex = (pthread_mutex_t) object;
    ps5_trace_done( "hamoopi: pthread_mutex_init", 0 );
    return 0;
}

int __wrap_pthread_mutex_lock( pthread_mutex_t * mutex )
{
    Ps5Mutex * object;
    pthread_t self;
    int result;
    int trace;

    if ( !mutex || !*mutex )
        return EINVAL;
    object = (Ps5Mutex *) *mutex;
    self = pthread_self();
    if ( object->count > 0 && pthread_equal( object->owner, self ) )
    {
        object->count++;
        return 0;
    }
    trace = ps5_mutex_trace( "hamoopi: lock" );
    result = __real_pthread_mutex_lock( &object->base );
    if ( result == 0 )
    {
        object->owner = self;
        object->count = 1;
    }
    if ( trace )
        ps5_trace_done( "hamoopi: lock", result );
    return result;
}

int __wrap_pthread_mutex_trylock( pthread_mutex_t * mutex )
{
    Ps5Mutex * object;
    pthread_t self;
    int result;

    if ( !mutex || !*mutex )
        return EINVAL;
    object = (Ps5Mutex *) *mutex;
    self = pthread_self();
    if ( object->count > 0 && pthread_equal( object->owner, self ) )
    {
        object->count++;
        return 0;
    }
    result = __real_pthread_mutex_trylock( &object->base );
    if ( result == 0 )
    {
        object->owner = self;
        object->count = 1;
    }
    return result;
}

int __wrap_pthread_mutex_unlock( pthread_mutex_t * mutex )
{
    Ps5Mutex * object;

    if ( !mutex || !*mutex )
        return EINVAL;
    object = (Ps5Mutex *) *mutex;
    if ( object->count > 1 )
    {
        object->count--;
        return 0;
    }
    object->count = 0;
    return __real_pthread_mutex_unlock( &object->base );
}

int __wrap_pthread_mutex_destroy( pthread_mutex_t * mutex )
{
    Ps5Mutex * object;
    int result;

    if ( !mutex || !*mutex )
        return EINVAL;
    object = (Ps5Mutex *) *mutex;
    result = __real_pthread_mutex_destroy( &object->base );
    free( object );
    *mutex = NULL;
    return result;
}

int __wrap_sceSystemServiceHideSplashScreen( void )
{
    int result;

    ps5_log_write( "hamoopi: hide splash" );
    result = __real_sceSystemServiceHideSplashScreen();
    ps5_trace_done( "hamoopi: hide splash", result );
    return result;
}

int __wrap_sceVideoOutOpen( int user, int bus, int index, const void * param )
{
    int result;

    ps5_log_write( "hamoopi: video open" );
    result = __real_sceVideoOutOpen( user, bus, index, param );
    ps5_trace_done( "hamoopi: video open", result );
    return result;
}

int __wrap_sceKernelAllocateMainDirectMemory( size_t len, size_t alignment, int type, intptr_t * phys )
{
    int result;

    ps5_log_write( "hamoopi: alloc direct" );
    result = __real_sceKernelAllocateMainDirectMemory( len, alignment, type, phys );
    ps5_trace_done( "hamoopi: alloc direct", result );
    return result;
}

int __wrap_sceKernelMapDirectMemory( void ** addr, size_t len, int prot, int flags, intptr_t phys, size_t alignment )
{
    int result;

    ps5_log_write( "hamoopi: map direct" );
    result = __real_sceKernelMapDirectMemory( addr, len, prot, flags, phys, alignment );
    ps5_trace_done( "hamoopi: map direct", result );
    return result;
}

int __wrap_sceKernelCreateEqueue( void * queue, const char * name )
{
    int result;

    ps5_log_write( "hamoopi: equeue" );
    result = __real_sceKernelCreateEqueue( queue, name );
    ps5_trace_done( "hamoopi: equeue", result );
    return result;
}

int __wrap_sceVideoOutAddFlipEvent( void * queue, int handle, void * arg )
{
    int result;

    ps5_log_write( "hamoopi: flip event" );
    result = __real_sceVideoOutAddFlipEvent( queue, handle, arg );
    ps5_trace_done( "hamoopi: flip event", result );
    return result;
}

int __wrap_sceVideoOutSetFlipRate( int handle, int rate )
{
    int result;

    ps5_log_write( "hamoopi: flip rate" );
    result = __real_sceVideoOutSetFlipRate( handle, rate );
    ps5_trace_done( "hamoopi: flip rate", result );
    return result;
}

int __wrap_sceVideoOutRegisterBuffers2( int handle, int set, int start, void * buffers, int count, void * attr, int option, void * arg )
{
    int result;

    ps5_log_write( "hamoopi: register buffers" );
    result = __real_sceVideoOutRegisterBuffers2( handle, set, start, buffers, count, attr, option, arg );
    ps5_trace_done( "hamoopi: register buffers", result );
    if ( result == 0 )
    {
        ps5_native_heap_enable();
        ps5_log_write( "hamoopi: video ready" );
    }
    return result;
}

int __wrap_sceUserServiceInitialize( void * params )
{
    int result;

    ps5_log_write( "hamoopi: user service" );
    result = __real_sceUserServiceInitialize( params );
    ps5_trace_done( "hamoopi: user service", result );
    return result;
}

int __wrap_sceUserServiceGetForegroundUser( int * user_id )
{
    int result;

    ps5_log_write( "hamoopi: foreground user" );
    result = __real_sceUserServiceGetForegroundUser( user_id );
    ps5_trace_done( "hamoopi: foreground user", result );
    ps5_after_foreground = 1;
    return result;
}

int __wrap_scePadInit( void )
{
    int result;

    ps5_log_write( "hamoopi: pad init" );
    result = __real_scePadInit();
    ps5_trace_done( "hamoopi: pad init", result );
    return result;
}

int __wrap_scePadOpen( int user_id, int type, int index, void * param )
{
    int result;

    ps5_log_write( "hamoopi: pad open" );
    result = __real_scePadOpen( user_id, type, index, param );
    ps5_trace_done( "hamoopi: pad open", result );
    return result;
}

int __wrap_sceUserServiceGetLoginUserIdList( int * user_ids )
{
    int result;

    static int traces = 0;
    int trace = traces < 1;

    if ( trace )
    {
        traces++;
        ps5_log_write( "hamoopi: login users" );
    }
    result = __real_sceUserServiceGetLoginUserIdList( user_ids );
    if ( trace )
        ps5_trace_done( "hamoopi: login users", result );
    return result;
}

int __wrap_scePadSetVibrationMode( int handle, int mode )
{
    int result;

    ps5_log_write( "hamoopi: pad vibration" );
    result = __real_scePadSetVibrationMode( handle, mode );
    ps5_trace_done( "hamoopi: pad vibration", result );
    return result;
}

int __wrap_scePadReadState( int handle, void * data )
{
    int result;
    static int traces = 0;
    int trace = traces < 1;

    if ( trace )
    {
        traces++;
        ps5_log_write( "hamoopi: pad read" );
    }
    result = __real_scePadReadState( handle, data );
    if ( trace )
        ps5_trace_done( "hamoopi: pad read", result );
    return result;
}

static void ps5_log_write_bytes( const char * data, size_t size )
{
    if ( ps5_log_fd < 0 || !data || !size )
        return;
    write( ps5_log_fd, data, size );
}

static void ps5_log_fatal_signal( int signal_number )
{
    static const char prefix[] = "hamoopi: fatal signal ";
    char number[ 12 ];
    unsigned int value;
    size_t length = 0;

    if ( ps5_log_handling_signal )
        _exit( 128 + signal_number );
    ps5_log_handling_signal = 1;

    value = signal_number < 0
        ? ( unsigned int )( -signal_number )
        : ( unsigned int ) signal_number;
    do
    {
        number[ length++ ] = ( char )( '0' + value % 10 );
        value /= 10;
    }
    while ( value && length < sizeof( number ) );

    ps5_log_write_bytes( prefix, sizeof( prefix ) - 1 );
    while ( length )
        ps5_log_write_bytes( &number[ --length ], 1 );
    ps5_log_write_bytes( "\n", 1 );

    signal( signal_number, SIG_DFL );
    raise( signal_number );
    _exit( 128 + signal_number );
}

static int ps5_log_open( const char * path )
{
    return open( path, O_WRONLY | O_CREAT | O_TRUNC | O_APPEND, 0666 );
}

static void ps5_log_initialize( void )
{
    const char * path = "/data/hamoopi/hamoopi.log";

    mkdir( "/data/hamoopi", 0777 );
    ps5_log_fd = ps5_log_open( path );
    if ( ps5_log_fd < 0 )
    {
        path = "/download0/hamoopi.log";
        ps5_log_fd = ps5_log_open( path );
    }
    if ( ps5_log_fd < 0 )
    {
        path = "/data/homebrew/PPSA80211/hamoopi.log";
        ps5_log_fd = ps5_log_open( path );
    }

    signal( SIGABRT, ps5_log_fatal_signal );
    signal( SIGBUS, ps5_log_fatal_signal );
    signal( SIGFPE, ps5_log_fatal_signal );
    signal( SIGILL, ps5_log_fatal_signal );
    signal( SIGSEGV, ps5_log_fatal_signal );

    if ( ps5_log_fd < 0 )
    {
        sceKernelDebugOutText( 0, "hamoopi: log file unavailable\n" );
        return;
    }

    FILE * stream = fopen( path, "a" );
    if ( stream )
    {
        setvbuf( stream, NULL, _IOLBF, 0 );
        __stdoutp = stream;
        __stderrp = stream;
    }
    ps5_log_write( "hamoopi: log started" );
    ps5_log_write( path );
}

__attribute__((constructor))
static void ps5_native_initialize_streams( void )
{
    ps5_log_initialize();
    __stdinp = fopen( "/dev/null", "r" );
    ps5_log_write( "hamoopi: native constructor entered" );
}
