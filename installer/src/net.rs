//! HTTPS, by the system: WinHTTP on Windows, curl on Linux. Both check the
//! certificate, and neither goes on from https to http.

use std::io;

use crate::update::Web;

/// The name GitHub gets to see, which its rules ask for.
const NAME: &str = "sotf-complete-setup";

pub struct Net;

fn https(address: &str) -> io::Result<&str> {
    address.strip_prefix("https://").ok_or_else(|| io::Error::new(io::ErrorKind::InvalidInput, "not an https address"))
}

fn too_large() -> io::Error {
    io::Error::new(io::ErrorKind::InvalidData, "the answer is too large")
}

#[cfg(windows)]
impl Web for Net {
    fn leads_to(&self, address: &str) -> io::Result<String> {
        windows::Request::send(https(address)?, false)?.location()
    }

    fn get(&self, address: &str, most: usize, loaded: &mut dyn FnMut(usize)) -> io::Result<Vec<u8>> {
        windows::Request::send(https(address)?, true)?.body(most, loaded)
    }
}

#[cfg(unix)]
impl Web for Net {
    fn leads_to(&self, address: &str) -> io::Result<String> {
        https(address)?;
        let out = curl(&["--max-time", "20", "--head", "--output", "/dev/null", "--write-out", "%{redirect_url}", address], 2048, &mut |_| ())?;
        String::from_utf8(out).map_err(io::Error::other)
    }

    fn get(&self, address: &str, most: usize, loaded: &mut dyn FnMut(usize)) -> io::Result<Vec<u8>> {
        https(address)?;
        // A slow connection may take its time, one that stands still may not.
        curl(&["--connect-timeout", "10", "--speed-limit", "1", "--speed-time", "30", "--location", address], most, loaded)
    }
}

#[cfg(unix)]
fn curl(args: &[&str], most: usize, loaded: &mut dyn FnMut(usize)) -> io::Result<Vec<u8>> {
    use std::io::Read;
    use std::process::{Command, Stdio};

    // --disable: without the user's own settings for curl. It has to come first.
    let always = ["--disable", "--silent", "--show-error", "--fail", "--proto", "=https", "--user-agent", NAME];
    let started = Command::new("curl").args(always).args(args).stdin(Stdio::null()).stdout(Stdio::piped()).stderr(Stdio::piped()).spawn();
    let mut curl = started.map_err(|e| if e.kind() == io::ErrorKind::NotFound { io::Error::other("curl is not installed") } else { e })?;
    let mut answer = curl.stdout.take().expect("a pipe");
    let (mut out, mut part) = (Vec::new(), vec![0u8; 64 << 10]);
    loop {
        let read = answer.read(&mut part)?;
        if read == 0 {
            break;
        }
        out.extend(&part[..read]);
        if out.len() > most {
            let _ = curl.kill();
            let _ = curl.wait();
            return Err(too_large());
        }
        loaded(out.len());
    }
    let done = curl.wait_with_output()?;
    if done.status.success() {
        Ok(out)
    } else {
        Err(io::Error::other(String::from_utf8_lossy(&done.stderr).trim().to_string()))
    }
}

#[cfg(windows)]
mod windows {
    use std::ffi::c_void;
    use std::io;
    use std::ptr::{null, null_mut};

    use crate::win32::{wide, Handle};

    #[link(name = "winhttp")]
    extern "system" {
        fn WinHttpOpen(agent: *const u16, access: u32, proxy: *const u16, bypass: *const u16, flags: u32) -> Handle;
        fn WinHttpSetTimeouts(handle: Handle, resolve: i32, connect: i32, send: i32, receive: i32) -> i32;
        fn WinHttpConnect(session: Handle, host: *const u16, port: u16, reserved: u32) -> Handle;
        fn WinHttpOpenRequest(
            connection: Handle,
            verb: *const u16,
            path: *const u16,
            version: *const u16,
            referrer: *const u16,
            types: *const *const u16,
            flags: u32,
        ) -> Handle;
        fn WinHttpSetOption(handle: Handle, option: u32, value: *const c_void, size: u32) -> i32;
        fn WinHttpSendRequest(request: Handle, headers: *const u16, headers_size: u32, body: *const c_void, body_size: u32, total: u32, context: usize) -> i32;
        fn WinHttpReceiveResponse(request: Handle, reserved: *mut c_void) -> i32;
        fn WinHttpQueryHeaders(request: Handle, what: u32, name: *const u16, value: *mut c_void, size: *mut u32, index: *mut u32) -> i32;
        fn WinHttpReadData(request: Handle, buffer: *mut c_void, size: u32, read: *mut u32) -> i32;
        fn WinHttpCloseHandle(handle: Handle) -> i32;
    }

    struct Owned(Handle);

    impl Owned {
        fn new(handle: Handle) -> io::Result<Owned> {
            if handle.is_null() {
                Err(io::Error::last_os_error())
            } else {
                Ok(Owned(handle))
            }
        }
    }

    impl Drop for Owned {
        fn drop(&mut self) {
            unsafe { WinHttpCloseHandle(self.0) };
        }
    }

    fn worked(result: i32) -> io::Result<()> {
        if result == 0 {
            Err(io::Error::last_os_error())
        } else {
            Ok(())
        }
    }

    /// A request that has its answer. The fields are closed in this order.
    pub struct Request {
        request: Owned,
        _connection: Owned,
        _session: Owned,
        status: u32,
    }

    impl Request {
        /// `address` is without "https://". With `follow` it goes where it is led to.
        pub fn send(address: &str, follow: bool) -> io::Result<Request> {
            const PROXY_OF_THE_SYSTEM: u32 = 4;
            const HTTPS_PORT: u16 = 443;
            const SECURE: u32 = 0x0080_0000;
            const REDIRECT_POLICY: u32 = 88;
            const NEVER: u32 = 0;
            const NOT_FROM_HTTPS_TO_HTTP: u32 = 1;
            const STATUS_AS_NUMBER: u32 = 19 | 0x2000_0000;
            let (host, path) = address.split_once('/').unwrap_or((address, ""));
            let (agent, host, path, verb) = (wide(super::NAME), wide(host), wide(format!("/{path}")), wide(if follow { "GET" } else { "HEAD" }));
            let policy = if follow { NOT_FROM_HTTPS_TO_HTTP } else { NEVER };
            unsafe {
                let session = Owned::new(WinHttpOpen(agent.as_ptr(), PROXY_OF_THE_SYSTEM, null(), null(), 0))?;
                worked(WinHttpSetTimeouts(session.0, 10_000, 10_000, 10_000, 30_000))?;
                let connection = Owned::new(WinHttpConnect(session.0, host.as_ptr(), HTTPS_PORT, 0))?;
                let request = Owned::new(WinHttpOpenRequest(connection.0, verb.as_ptr(), path.as_ptr(), null(), null(), null(), SECURE))?;
                worked(WinHttpSetOption(request.0, REDIRECT_POLICY, (&raw const policy).cast(), 4))?;
                worked(WinHttpSendRequest(request.0, null(), 0, null(), 0, 0, 0))?;
                worked(WinHttpReceiveResponse(request.0, null_mut()))?;
                let (mut status, mut size) = (0u32, 4u32);
                worked(WinHttpQueryHeaders(request.0, STATUS_AS_NUMBER, null(), (&raw mut status).cast(), &mut size, null_mut()))?;
                Ok(Request { request, _connection: connection, _session: session, status })
            }
        }

        fn unexpected(&self) -> io::Error {
            io::Error::other(format!("HTTP {}", self.status))
        }

        pub fn location(&self) -> io::Result<String> {
            const LOCATION: u32 = 33;
            if !(300..400).contains(&self.status) {
                return Err(self.unexpected());
            }
            let mut text = [0u16; 2048];
            let mut size = size_of_val(&text) as u32;
            unsafe { worked(WinHttpQueryHeaders(self.request.0, LOCATION, null(), text.as_mut_ptr().cast(), &mut size, null_mut()))? };
            Ok(String::from_utf16_lossy(&text[..size as usize / 2]))
        }

        pub fn body(&self, most: usize, loaded: &mut dyn FnMut(usize)) -> io::Result<Vec<u8>> {
            if self.status != 200 {
                return Err(self.unexpected());
            }
            let (mut out, mut part) = (Vec::new(), vec![0u8; 64 << 10]);
            loop {
                let mut read = 0;
                unsafe { worked(WinHttpReadData(self.request.0, part.as_mut_ptr().cast(), part.len() as u32, &mut read))? };
                if read == 0 {
                    return Ok(out);
                }
                out.extend(&part[..read as usize]);
                if out.len() > most {
                    return Err(super::too_large());
                }
                loaded(out.len());
            }
        }
    }
}
