//! Strict Rust parity port of `app/src/main/cpp/bridge/vine_bridge.{h,cpp}`.
//!
//! Unified host-bridge wire protocol (v1) for anYemu: framed Unix-domain
//! control + buffer transport supporting `SCM_RIGHTS` fd passing.

use libc::{
    c_char, c_int, c_uint, c_ushort, c_void, iovec, mode_t, msghdr, sockaddr,
    sockaddr_un, AF_UNIX, EINTR, EINVAL, EMSGSIZE, ENAMETOOLONG, EPROTO, SCM_RIGHTS,
    SOCK_STREAM, SOL_SOCKET,
};
use std::ffi::CStr;
use std::mem;
use std::os::unix::io::RawFd;
use std::ptr;

pub const VINE_BRIDGE_MAGIC: u32 = 0x5642_5247; // "VBRG"
pub const VINE_BRIDGE_VERSION: u16 = 1;
pub const VINE_BRIDGE_MAX_FDS: usize = 4;
pub const VINE_BRIDGE_MAX_PAYLOAD: usize = 1 << 20; // 1 MiB
pub const VINE_BRIDGE_HDR_SIZE: usize = 24;

pub const VINE_FLAG_RESPONSE: u16 = 1 << 0;
pub const VINE_FLAG_ERROR: u16 = 1 << 1;
pub const VINE_FLAG_EVENT: u16 = 1 << 2;

/// Subsystem identifiers matching `vine_bridge_subsys_t`.
#[repr(u16)]
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum VineSubsys {
    Ctrl = 0,
    Display = 1,
    Input = 2,
    Audio = 3,
    Camera = 4,
    Sensors = 5,
    Flash = 6,
    Haptics = 7,
}

impl VineSubsys {
    pub fn from_u16(v: u16) -> Option<Self> {
        match v {
            0 => Some(Self::Ctrl),
            1 => Some(Self::Display),
            2 => Some(Self::Input),
            3 => Some(Self::Audio),
            4 => Some(Self::Camera),
            5 => Some(Self::Sensors),
            6 => Some(Self::Flash),
            7 => Some(Self::Haptics),
            _ => None,
        }
    }
}

/// Common CTRL opcodes (`VINE_SUBSYS_CTRL`).
pub mod ctrl_op {
    pub const VINE_CTRL_HELLO: u16 = 1;
    pub const VINE_CTRL_PING: u16 = 2;
    pub const VINE_CTRL_ERROR: u16 = 3;
}

/// CAMERA opcodes (`VINE_SUBSYS_CAMERA`).
pub mod cam_op {
    pub const VINE_CAM_LIST: u16 = 1;
    pub const VINE_CAM_OPEN: u16 = 2;
    pub const VINE_CAM_CONFIGURE: u16 = 3;
    pub const VINE_CAM_CAPTURE: u16 = 4;
    pub const VINE_CAM_CLOSE: u16 = 5;
}

/// Wire header matching `struct __attribute__((packed)) vine_bridge_hdr`.
///
/// Uses host endianness (little-endian on ARM64/x86_64) to match the C struct.
#[repr(C, packed)]
#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub struct VineBridgeHdr {
    pub magic: u32,
    pub version: u16,
    pub subsys: u16,
    pub opcode: u16,
    pub flags: u16,
    pub seq: u32,
    pub payload_len: u32,
    pub fd_count: u16,
    pub reserved: u16,
}

impl VineBridgeHdr {
    pub fn new(
        subsys: u16,
        opcode: u16,
        flags: u16,
        seq: u32,
        payload_len: u32,
        fd_count: u16,
    ) -> Self {
        Self {
            magic: VINE_BRIDGE_MAGIC,
            version: VINE_BRIDGE_VERSION,
            subsys,
            opcode,
            flags,
            seq,
            payload_len,
            fd_count,
            reserved: 0,
        }
    }

    /// Encode header into its exact 24-byte wire representation (host endian).
    pub fn to_ne_bytes(self) -> [u8; VINE_BRIDGE_HDR_SIZE] {
        let mut buf = [0u8; VINE_BRIDGE_HDR_SIZE];
        buf[0..4].copy_from_slice(&{ self.magic }.to_ne_bytes());
        buf[4..6].copy_from_slice(&{ self.version }.to_ne_bytes());
        buf[6..8].copy_from_slice(&{ self.subsys }.to_ne_bytes());
        buf[8..10].copy_from_slice(&{ self.opcode }.to_ne_bytes());
        buf[10..12].copy_from_slice(&{ self.flags }.to_ne_bytes());
        buf[12..16].copy_from_slice(&{ self.seq }.to_ne_bytes());
        buf[16..20].copy_from_slice(&{ self.payload_len }.to_ne_bytes());
        buf[20..22].copy_from_slice(&{ self.fd_count }.to_ne_bytes());
        buf[22..24].copy_from_slice(&{ self.reserved }.to_ne_bytes());
        buf
    }

    /// Decode header from 24 raw bytes (host endian) without validating magic/version.
    pub fn from_ne_bytes(buf: &[u8; VINE_BRIDGE_HDR_SIZE]) -> Self {
        Self {
            magic: u32::from_ne_bytes([buf[0], buf[1], buf[2], buf[3]]),
            version: u16::from_ne_bytes([buf[4], buf[5]]),
            subsys: u16::from_ne_bytes([buf[6], buf[7]]),
            opcode: u16::from_ne_bytes([buf[8], buf[9]]),
            flags: u16::from_ne_bytes([buf[10], buf[11]]),
            seq: u32::from_ne_bytes([buf[12], buf[13], buf[14], buf[15]]),
            payload_len: u32::from_ne_bytes([buf[16], buf[17], buf[18], buf[19]]),
            fd_count: u16::from_ne_bytes([buf[20], buf[21]]),
            reserved: u16::from_ne_bytes([buf[22], buf[23]]),
        }
    }

    /// Validate magic and version fields, matching `vine_bridge_recv`.
    pub fn validate(&self) -> Result<(), c_int> {
        let magic = { self.magic };
        let version = { self.version };
        if magic != VINE_BRIDGE_MAGIC || version != VINE_BRIDGE_VERSION {
            return Err(EPROTO);
        }
        Ok(())
    }
}

#[cfg(any(target_os = "linux", target_os = "android"))]
mod sys {
    use libc::{c_int, c_void, sockaddr, socklen_t, MSG_CMSG_CLOEXEC, MSG_NOSIGNAL, SOCK_CLOEXEC};

    pub const SEND_FLAGS: c_int = MSG_NOSIGNAL;
    pub const RECV_FLAGS: c_int = MSG_CMSG_CLOEXEC;
    pub const SOCK_EXTRA_FLAGS: c_int = SOCK_CLOEXEC;

    pub unsafe fn accept_cloexec(listen_fd: c_int) -> c_int {
        libc::accept4(listen_fd, std::ptr::null_mut(), std::ptr::null_mut(), SOCK_CLOEXEC)
    }

    pub unsafe fn configure_sock(_fd: c_int) {}

    pub unsafe fn set_cloexec(_fd: c_int) {}

    pub unsafe fn bind_addr(fd: c_int, addr: *const sockaddr, len: socklen_t) -> c_int {
        libc::bind(fd, addr, len)
    }

    pub fn _unused(_: *const c_void) {}
}

#[cfg(not(any(target_os = "linux", target_os = "android")))]
mod sys {
    use libc::{c_int, sockaddr, socklen_t, FD_CLOEXEC, F_GETFD, F_SETFD, SOL_SOCKET, SO_NOSIGPIPE};

    pub const SEND_FLAGS: c_int = 0;
    pub const RECV_FLAGS: c_int = 0;
    pub const SOCK_EXTRA_FLAGS: c_int = 0;

    pub unsafe fn accept_cloexec(listen_fd: c_int) -> c_int {
        let fd = libc::accept(listen_fd, std::ptr::null_mut(), std::ptr::null_mut());
        if fd >= 0 {
            set_cloexec(fd);
            configure_sock(fd);
        }
        fd
    }

    pub unsafe fn configure_sock(fd: c_int) {
        let one: c_int = 1;
        libc::setsockopt(
            fd,
            SOL_SOCKET,
            SO_NOSIGPIPE,
            (&one as *const c_int).cast(),
            std::mem::size_of::<c_int>() as socklen_t,
        );
    }

    pub unsafe fn set_cloexec(fd: c_int) {
        let flags = libc::fcntl(fd, F_GETFD);
        if flags >= 0 {
            libc::fcntl(fd, F_SETFD, flags | FD_CLOEXEC);
        }
    }

    pub unsafe fn bind_addr(fd: c_int, addr: *const sockaddr, len: socklen_t) -> c_int {
        libc::bind(fd, addr, len)
    }
}

#[inline]
fn set_errno(e: c_int) {
    #[cfg(any(target_os = "macos", target_os = "ios", target_os = "freebsd"))]
    unsafe {
        *libc::__error() = e;
    }
    #[cfg(any(target_os = "linux", target_os = "android"))]
    unsafe {
        *libc::__errno_location() = e;
    }
}

#[inline]
fn get_errno() -> c_int {
    #[cfg(any(target_os = "macos", target_os = "ios", target_os = "freebsd"))]
    unsafe {
        *libc::__error()
    }
    #[cfg(any(target_os = "linux", target_os = "android"))]
    unsafe {
        *libc::__errno_location()
    }
}

fn cmsg_space_bytes(num_fds: usize) -> usize {
    unsafe { libc::CMSG_SPACE((num_fds * mem::size_of::<c_int>()) as c_uint) as usize }
}

fn send_all(fd: RawFd, mut ptr: *const u8, mut len: usize) -> c_int {
    while len > 0 {
        let n = unsafe { libc::send(fd, ptr.cast::<c_void>(), len, sys::SEND_FLAGS) };
        if n < 0 {
            if get_errno() == EINTR {
                continue;
            }
            return -1;
        }
        ptr = unsafe { ptr.add(n as usize) };
        len -= n as usize;
    }
    0
}

fn build_sockaddr_un(path: &[u8]) -> Result<sockaddr_un, c_int> {
    if path.is_empty() {
        return Err(EINVAL);
    }
    let mut addr: sockaddr_un = unsafe { mem::zeroed() };
    if path.len() >= addr.sun_path.len() {
        return Err(ENAMETOOLONG);
    }
    addr.sun_family = AF_UNIX as _;
    unsafe {
        ptr::copy_nonoverlapping(
            path.as_ptr().cast::<c_char>(),
            addr.sun_path.as_mut_ptr(),
            path.len(),
        );
    }
    Ok(addr)
}

/// Idiomatic Rust wrapper: create, bind, chmod, and listen on a Unix stream socket.
pub fn listen(path: &str, mode: u32) -> std::io::Result<RawFd> {
    let cpath = std::ffi::CString::new(path)
        .map_err(|_| std::io::Error::from_raw_os_error(EINVAL))?;
    let fd = unsafe { vine_bridge_listen(cpath.as_ptr(), mode) };
    if fd < 0 {
        Err(std::io::Error::last_os_error())
    } else {
        Ok(fd)
    }
}

/// Idiomatic Rust wrapper: accept a client connection with `CLOEXEC`.
pub fn accept(listen_fd: RawFd) -> std::io::Result<RawFd> {
    let fd = unsafe { vine_bridge_accept(listen_fd) };
    if fd < 0 {
        Err(std::io::Error::last_os_error())
    } else {
        Ok(fd)
    }
}

/// Idiomatic Rust wrapper: connect to a Unix stream socket with `CLOEXEC`.
pub fn connect(path: &str) -> std::io::Result<RawFd> {
    let cpath = std::ffi::CString::new(path)
        .map_err(|_| std::io::Error::from_raw_os_error(EINVAL))?;
    let fd = unsafe { vine_bridge_connect(cpath.as_ptr()) };
    if fd < 0 {
        Err(std::io::Error::last_os_error())
    } else {
        Ok(fd)
    }
}

/// Idiomatic Rust wrapper: send a framed message with optional payload and `SCM_RIGHTS` fds.
#[allow(clippy::too_many_arguments)]
pub fn send(
    fd: RawFd,
    subsys: u16,
    opcode: u16,
    flags: u16,
    seq: u32,
    payload: &[u8],
    fds: &[RawFd],
) -> std::io::Result<()> {
    if payload.len() > VINE_BRIDGE_MAX_PAYLOAD || fds.len() > VINE_BRIDGE_MAX_FDS {
        return Err(std::io::Error::from_raw_os_error(EINVAL));
    }
    let payload_ptr = if payload.is_empty() {
        ptr::null()
    } else {
        payload.as_ptr().cast::<c_void>()
    };
    let fds_ptr = if fds.is_empty() {
        ptr::null()
    } else {
        fds.as_ptr()
    };
    let rc = unsafe {
        vine_bridge_send(
            fd,
            subsys,
            opcode,
            flags,
            seq,
            payload_ptr,
            payload.len() as c_uint,
            fds_ptr,
            fds.len() as c_ushort,
        )
    };
    if rc < 0 {
        Err(std::io::Error::last_os_error())
    } else {
        Ok(())
    }
}

/// Idiomatic Rust wrapper: receive a framed message. Returns `Ok(0)` on clean EOF,
/// or `Ok(header_len + payload_len)` on success.
pub fn recv(
    fd: RawFd,
    hdr: &mut VineBridgeHdr,
    payload: &mut [u8],
    fds: &mut [RawFd],
) -> std::io::Result<usize> {
    let payload_ptr = if payload.is_empty() {
        ptr::null_mut()
    } else {
        payload.as_mut_ptr().cast::<c_void>()
    };
    let fds_ptr = if fds.is_empty() {
        ptr::null_mut()
    } else {
        fds.as_mut_ptr()
    };
    let rc = unsafe {
        vine_bridge_recv(
            fd,
            hdr as *mut VineBridgeHdr,
            payload_ptr,
            payload.len() as c_uint,
            fds_ptr,
            fds.len() as c_ushort,
        )
    };
    if rc < 0 {
        Err(std::io::Error::last_os_error())
    } else {
        Ok(rc as usize)
    }
}

/// Idiomatic Rust wrapper: close any non-negative fds in the slice and reset them to `-1`.
pub fn close_fds(fds: &mut [RawFd]) {
    unsafe { vine_bridge_close_fds(fds.as_mut_ptr(), fds.len() as c_ushort) };
}

// ---------------------------------------------------------------------------
// C-ABI parity surface matching app/src/main/cpp/bridge/vine_bridge.h
// ---------------------------------------------------------------------------

#[no_mangle]
pub unsafe extern "C" fn vine_bridge_listen(path: *const c_char, mode: c_uint) -> c_int {
    if path.is_null() {
        set_errno(EINVAL);
        return -1;
    }
    let bytes = CStr::from_ptr(path).to_bytes();
    let addr = match build_sockaddr_un(bytes) {
        Ok(a) => a,
        Err(e) => {
            set_errno(e);
            return -1;
        }
    };
    libc::unlink(path);
    let fd = libc::socket(AF_UNIX, SOCK_STREAM | sys::SOCK_EXTRA_FLAGS, 0);
    if fd < 0 {
        return -1;
    }
    sys::set_cloexec(fd);
    sys::configure_sock(fd);
    if sys::bind_addr(
        fd,
        (&addr as *const sockaddr_un).cast::<sockaddr>(),
        mem::size_of::<sockaddr_un>() as _,
    ) != 0
        || libc::chmod(path, mode as mode_t) != 0
        || libc::listen(fd, 8) != 0
    {
        let e = get_errno();
        libc::close(fd);
        set_errno(e);
        return -1;
    }
    fd
}

#[no_mangle]
pub unsafe extern "C" fn vine_bridge_accept(listen_fd: c_int) -> c_int {
    sys::accept_cloexec(listen_fd)
}

#[no_mangle]
pub unsafe extern "C" fn vine_bridge_connect(path: *const c_char) -> c_int {
    if path.is_null() {
        set_errno(EINVAL);
        return -1;
    }
    let bytes = CStr::from_ptr(path).to_bytes();
    let addr = match build_sockaddr_un(bytes) {
        Ok(a) => a,
        Err(e) => {
            set_errno(e);
            return -1;
        }
    };
    let fd = libc::socket(AF_UNIX, SOCK_STREAM | sys::SOCK_EXTRA_FLAGS, 0);
    if fd < 0 {
        return -1;
    }
    sys::set_cloexec(fd);
    sys::configure_sock(fd);
    if libc::connect(
        fd,
        (&addr as *const sockaddr_un).cast::<sockaddr>(),
        mem::size_of::<sockaddr_un>() as _,
    ) != 0
    {
        let e = get_errno();
        libc::close(fd);
        set_errno(e);
        return -1;
    }
    fd
}

#[no_mangle]
pub unsafe extern "C" fn vine_bridge_send(
    fd: c_int,
    subsys: c_ushort,
    opcode: c_ushort,
    flags: c_ushort,
    seq: c_uint,
    payload: *const c_void,
    payload_len: c_uint,
    fds: *const c_int,
    nfds: c_ushort,
) -> c_int {
    if (payload_len as usize) > VINE_BRIDGE_MAX_PAYLOAD || (nfds as usize) > VINE_BRIDGE_MAX_FDS {
        set_errno(EINVAL);
        return -1;
    }
    let hdr = VineBridgeHdr::new(subsys, opcode, flags, seq, payload_len, nfds);
    let mut iov = [
        iovec {
            iov_base: (&hdr as *const VineBridgeHdr).cast_mut().cast::<c_void>(),
            iov_len: mem::size_of::<VineBridgeHdr>(),
        },
        iovec {
            iov_base: payload.cast_mut(),
            iov_len: payload_len as usize,
        },
    ];

    let mut msg: msghdr = mem::zeroed();
    msg.msg_iov = iov.as_mut_ptr();
    msg.msg_iovlen = if payload_len > 0 { 2 } else { 1 } as _;

    // Stack-allocated aligned buffer matching C++ `char cbuf[CMSG_SPACE(sizeof(int) * VINE_BRIDGE_MAX_FDS)]{};`
    let cbuf_cap = cmsg_space_bytes(VINE_BRIDGE_MAX_FDS);
    let mut cbuf = [0usize; 8];
    debug_assert!(cbuf_cap <= mem::size_of_val(&cbuf));
    if nfds > 0 {
        let fd_bytes = (nfds as usize) * mem::size_of::<c_int>();
        msg.msg_control = cbuf.as_mut_ptr().cast::<c_void>();
        msg.msg_controllen = libc::CMSG_SPACE(fd_bytes as c_uint) as _;
        let c = libc::CMSG_FIRSTHDR(&msg);
        (*c).cmsg_level = SOL_SOCKET;
        (*c).cmsg_type = SCM_RIGHTS;
        (*c).cmsg_len = libc::CMSG_LEN(fd_bytes as c_uint) as _;
        ptr::copy_nonoverlapping(fds.cast::<u8>(), libc::CMSG_DATA(c), fd_bytes);
    }

    loop {
        let n = libc::sendmsg(fd, &msg, sys::SEND_FLAGS);
        if n < 0 {
            if get_errno() == EINTR {
                continue;
            }
            return -1;
        }
        let sent = n as usize;
        if sent < mem::size_of::<VineBridgeHdr>() {
            return -1;
        }
        if payload_len > 0 && sent < mem::size_of::<VineBridgeHdr>() + (payload_len as usize) {
            let rem_off = sent - mem::size_of::<VineBridgeHdr>();
            let rem_len = (payload_len as usize) - rem_off;
            if send_all(fd, payload.cast::<u8>().add(rem_off), rem_len) != 0 {
                return -1;
            }
        }
        return 0;
    }
}

#[no_mangle]
pub unsafe extern "C" fn vine_bridge_recv(
    fd: c_int,
    hdr: *mut VineBridgeHdr,
    payload: *mut c_void,
    payload_cap: c_uint,
    fds: *mut c_int,
    fd_cap: c_ushort,
) -> c_int {
    if hdr.is_null() {
        set_errno(EINVAL);
        return -1;
    }
    let mut iov = iovec {
        iov_base: hdr.cast::<c_void>(),
        iov_len: mem::size_of::<VineBridgeHdr>(),
    };
    let cbuf_cap = cmsg_space_bytes(VINE_BRIDGE_MAX_FDS);
    let mut cbuf = [0usize; 8];
    debug_assert!(cbuf_cap <= mem::size_of_val(&cbuf));
    let mut msg: msghdr = mem::zeroed();
    msg.msg_iov = &mut iov;
    msg.msg_iovlen = 1 as _;
    msg.msg_control = cbuf.as_mut_ptr().cast::<c_void>();
    msg.msg_controllen = cbuf_cap as _;

    let mut n;
    loop {
        n = libc::recvmsg(fd, &mut msg, sys::RECV_FLAGS);
        if n < 0 && get_errno() == EINTR {
            continue;
        }
        break;
    }
    if n <= 0 {
        return if n == 0 { 0 } else { -1 };
    }
    if (n as usize) != mem::size_of::<VineBridgeHdr>() {
        set_errno(EPROTO);
        return -1;
    }
    if let Err(e) = (*hdr).validate() {
        set_errno(e);
        return -1;
    }

    let mut got_fds: usize = 0;
    let mut c = libc::CMSG_FIRSTHDR(&msg);
    let cmsg_hdr_len = libc::CMSG_LEN(0) as usize;
    while !c.is_null() {
        if (*c).cmsg_level == SOL_SOCKET && (*c).cmsg_type == SCM_RIGHTS {
            let count = ((*c).cmsg_len as usize - cmsg_hdr_len) / mem::size_of::<c_int>();
            let rfds = libc::CMSG_DATA(c).cast::<c_int>();
            for i in 0..count {
                let rfd = ptr::read_unaligned(rfds.add(i));
                if !fds.is_null() && got_fds < (fd_cap as usize) {
                    sys::set_cloexec(rfd);
                    *fds.add(got_fds) = rfd;
                    got_fds += 1;
                } else {
                    libc::close(rfd);
                }
            }
        }
        c = libc::CMSG_NXTHDR(&msg, c);
    }

    let payload_len = { (*hdr).payload_len } as usize;
    if payload_len > VINE_BRIDGE_MAX_PAYLOAD {
        set_errno(EMSGSIZE);
        return -1;
    }
    if payload_len > 0 {
        if payload.is_null() || payload_len > (payload_cap as usize) {
            set_errno(EMSGSIZE);
            return -1;
        }
        let mut off = 0usize;
        let out = payload.cast::<u8>();
        while off < payload_len {
            let r = libc::recv(fd, out.add(off).cast::<c_void>(), payload_len - off, 0);
            if r < 0 {
                if get_errno() == EINTR {
                    continue;
                }
                return -1;
            }
            if r == 0 {
                set_errno(EPROTO);
                return -1;
            }
            off += r as usize;
        }
    }
    (mem::size_of::<VineBridgeHdr>() + payload_len) as c_int
}

#[no_mangle]
pub unsafe extern "C" fn vine_bridge_close_fds(fds: *mut c_int, nfds: c_ushort) {
    if fds.is_null() {
        return;
    }
    for i in 0..(nfds as usize) {
        let f = *fds.add(i);
        if f >= 0 {
            libc::close(f);
            *fds.add(i) = -1;
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::io::{Read, Write};
    use std::os::unix::io::FromRawFd;
    use std::thread;

    fn temp_sock_path(tag: &str) -> String {
        let pid = std::process::id();
        format!("/tmp/vine_bridge_test_{}_{}.sock", pid, tag)
    }

    #[test]
    fn constants_match_c_header() {
        assert_eq!(VINE_BRIDGE_MAGIC, 0x5642_5247);
        assert_eq!(&VINE_BRIDGE_MAGIC.to_be_bytes(), b"VBRG");
        assert_eq!(VINE_BRIDGE_VERSION, 1);
        assert_eq!(VINE_BRIDGE_MAX_FDS, 4);
        assert_eq!(VINE_BRIDGE_MAX_PAYLOAD, 1 << 20);
        assert_eq!(VINE_FLAG_RESPONSE, 1);
        assert_eq!(VINE_FLAG_ERROR, 2);
        assert_eq!(VINE_FLAG_EVENT, 4);
        assert_eq!(ctrl_op::VINE_CTRL_HELLO, 1);
        assert_eq!(ctrl_op::VINE_CTRL_PING, 2);
        assert_eq!(ctrl_op::VINE_CTRL_ERROR, 3);
        assert_eq!(cam_op::VINE_CAM_LIST, 1);
        assert_eq!(cam_op::VINE_CAM_OPEN, 2);
        assert_eq!(cam_op::VINE_CAM_CONFIGURE, 3);
        assert_eq!(cam_op::VINE_CAM_CAPTURE, 4);
        assert_eq!(cam_op::VINE_CAM_CLOSE, 5);
        assert_eq!(VineSubsys::Ctrl as u16, 0);
        assert_eq!(VineSubsys::Display as u16, 1);
        assert_eq!(VineSubsys::Input as u16, 2);
        assert_eq!(VineSubsys::Audio as u16, 3);
        assert_eq!(VineSubsys::Camera as u16, 4);
        assert_eq!(VineSubsys::Sensors as u16, 5);
        assert_eq!(VineSubsys::Flash as u16, 6);
        assert_eq!(VineSubsys::Haptics as u16, 7);
    }

    #[test]
    fn header_layout_and_offsets_match_packed_c_struct() {
        assert_eq!(mem::size_of::<VineBridgeHdr>(), 24);
        let h = VineBridgeHdr::new(
            VineSubsys::Camera as u16,
            cam_op::VINE_CAM_CAPTURE,
            VINE_FLAG_RESPONSE,
            0xDEAD_BEEF,
            1024,
            2,
        );
        let base = (&h as *const VineBridgeHdr) as usize;
        assert_eq!(ptr::addr_of!(h.magic) as usize - base, 0);
        assert_eq!(ptr::addr_of!(h.version) as usize - base, 4);
        assert_eq!(ptr::addr_of!(h.subsys) as usize - base, 6);
        assert_eq!(ptr::addr_of!(h.opcode) as usize - base, 8);
        assert_eq!(ptr::addr_of!(h.flags) as usize - base, 10);
        assert_eq!(ptr::addr_of!(h.seq) as usize - base, 12);
        assert_eq!(ptr::addr_of!(h.payload_len) as usize - base, 16);
        assert_eq!(ptr::addr_of!(h.fd_count) as usize - base, 20);
        assert_eq!(ptr::addr_of!(h.reserved) as usize - base, 22);

        let bytes = h.to_ne_bytes();
        let decoded = VineBridgeHdr::from_ne_bytes(&bytes);
        assert_eq!(h, decoded);
        assert_eq!(decoded.validate(), Ok(()));
    }

    #[test]
    fn header_validation_rejects_bad_magic_and_version() {
        let mut h = VineBridgeHdr::new(0, 1, 0, 1, 0, 0);
        h.magic = 0x1234_5678;
        assert_eq!(h.validate(), Err(EPROTO));

        h.magic = VINE_BRIDGE_MAGIC;
        h.version = 2;
        assert_eq!(h.validate(), Err(EPROTO));
    }

    #[test]
    fn validation_errors_match_c_implementation() {
        assert_eq!(listen("", 0o600).unwrap_err().raw_os_error(), Some(EINVAL));
        assert_eq!(connect("").unwrap_err().raw_os_error(), Some(EINVAL));
        let too_long = "a".repeat(256);
        assert_eq!(
            listen(&too_long, 0o600).unwrap_err().raw_os_error(),
            Some(ENAMETOOLONG)
        );
        assert_eq!(
            connect(&too_long).unwrap_err().raw_os_error(),
            Some(ENAMETOOLONG)
        );

        let big = vec![0u8; VINE_BRIDGE_MAX_PAYLOAD + 1];
        assert_eq!(
            send(-1, 0, 0, 0, 0, &big, &[]).unwrap_err().raw_os_error(),
            Some(EINVAL)
        );
        let fds = [1, 2, 3, 4, 5];
        assert_eq!(
            send(-1, 0, 0, 0, 0, &[], &fds).unwrap_err().raw_os_error(),
            Some(EINVAL)
        );
    }

    #[test]
    fn unix_socket_roundtrip_payload_and_scm_rights() {
        let sock = temp_sock_path("roundtrip");
        let lfd = listen(&sock, 0o600).expect("listen failed");
        let sock_clone = sock.clone();

        let server = thread::spawn(move || {
            let cfd = accept(lfd).expect("accept failed");

            // 1. Empty PING
            let mut hdr = VineBridgeHdr::default();
            let n = recv(cfd, &mut hdr, &mut [], &mut []).expect("recv ping");
            assert_eq!(n, VINE_BRIDGE_HDR_SIZE);
            assert_eq!({ hdr.subsys }, VineSubsys::Ctrl as u16);
            assert_eq!({ hdr.opcode }, ctrl_op::VINE_CTRL_PING);
            assert_eq!({ hdr.seq }, 7);
            assert_eq!({ hdr.payload_len }, 0);

            // 2. Payload + SCM_RIGHTS fd passing
            let mut buf = vec![0u8; 4096];
            let mut fds = [-1; VINE_BRIDGE_MAX_FDS];
            let n = recv(cfd, &mut hdr, &mut buf, &mut fds).expect("recv payload+fd");
            assert_eq!(n, VINE_BRIDGE_HDR_SIZE + 13);
            assert_eq!(&buf[..13], b"hello, bridge");
            assert_eq!({ hdr.fd_count }, 1);
            assert!(fds[0] >= 0);

            let mut pipe_file = unsafe { std::fs::File::from_raw_fd(fds[0]) };
            let mut msg = String::new();
            pipe_file.read_to_string(&mut msg).expect("read pipe");
            assert_eq!(msg, "fd-payload");

            // 3. Close triggers EOF (Ok(0))
            let eof = recv(cfd, &mut hdr, &mut buf, &mut fds).expect("recv eof");
            assert_eq!(eof, 0);

            unsafe {
                libc::close(cfd);
                libc::close(lfd);
            }
        });

        let cfd = connect(&sock_clone).expect("connect failed");

        // 1. Send empty PING
        send(cfd, VineSubsys::Ctrl as u16, ctrl_op::VINE_CTRL_PING, 0, 7, &[], &[])
            .expect("send ping");

        // 2. Send payload + pipe read fd via SCM_RIGHTS
        let mut pfd = [0 as c_int; 2];
        assert_eq!(unsafe { libc::pipe(pfd.as_mut_ptr()) }, 0);
        let mut writer = unsafe { std::fs::File::from_raw_fd(pfd[1]) };
        writer.write_all(b"fd-payload").expect("write pipe");
        drop(writer);

        send(
            cfd,
            VineSubsys::Camera as u16,
            cam_op::VINE_CAM_CAPTURE,
            VINE_FLAG_RESPONSE,
            42,
            b"hello, bridge",
            &[pfd[0]],
        )
        .expect("send payload+fd");
        let mut to_close = [pfd[0]];
        close_fds(&mut to_close);
        assert_eq!(to_close[0], -1);

        unsafe { libc::close(cfd) };
        server.join().expect("server thread panicked");
        let _ = std::fs::remove_file(&sock);
    }

    #[test]
    fn recv_rejects_oversized_buffer() {
        let sock = temp_sock_path("emsgsize");
        let lfd = listen(&sock, 0o600).expect("listen failed");
        let sock_clone = sock.clone();

        let server = thread::spawn(move || {
            let cfd = accept(lfd).expect("accept");
            let mut hdr = VineBridgeHdr::default();
            let mut tiny = [0u8; 4];
            let err = recv(cfd, &mut hdr, &mut tiny, &mut []).unwrap_err();
            assert_eq!(err.raw_os_error(), Some(EMSGSIZE));
            unsafe {
                libc::close(cfd);
                libc::close(lfd);
            }
        });

        let cfd = connect(&sock_clone).expect("connect");
        send(cfd, 0, 1, 0, 1, &[1, 2, 3, 4, 5, 6, 7, 8], &[]).expect("send");
        unsafe { libc::close(cfd) };
        server.join().expect("server panicked");
        let _ = std::fs::remove_file(&sock);
    }
}
