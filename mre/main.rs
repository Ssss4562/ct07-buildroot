// SPDX-License-Identifier: GPL-3.0-or-later
// CT07 frontend. Input fd 3 is the selected file. Stdin/stdout are the phone socket.
use std::fs::{self, File};
use std::io::{self, Read, Write};
use std::os::fd::FromRawFd;
use std::time::{Duration, Instant};
use vxpemu_core::{read_package_info, HaltReason, VxpKey, VxpMachine, FRAME_RATE};

fn key(k: u8) -> Option<VxpKey> {
    use VxpKey::*;
    Some(match k {
        b'0'..=b'9' => N(k - b'0'),
        b'*' => Star,
        b'#' => Pound,
        b'l' => Lsk,
        b'r' => Rsk,
        b'o' | b'g' => Ok,
        b'U' => Up,
        b'D' => Down,
        b'L' => Left,
        b'R' => Right,
        _ => return None,
    })
}

fn run(package: &[u8], check: bool) -> Result<(), i32> {
    let info = read_package_info(package, Some("vxp")).map_err(|e| {
        eprintln!("MRE: {e:?}");
        51
    })?;
    let mut vm = VxpMachine::new(info).map_err(|e| {
        eprintln!("MRE: {e:?}");
        51
    })?;
    if !check {
        let dir = format!("/app-{:08x}", crc32fast::hash(package));
        if fs::create_dir_all(&dir).is_ok() {
            vm.set_persist_dir(dir);
        }
    }
    let period = Duration::from_nanos(1_000_000_000 / FRAME_RATE as u64);
    let mut previous = Vec::new();
    let mut rgb = vec![0u8; 240 * 320 * 3];
    let mut out = io::stdout().lock();
    let mut event = libc::pollfd {
        fd: 0,
        events: libc::POLLIN,
        revents: 0,
    };
    let mut next = Instant::now();
    loop {
        // Preserve press and release on separate guest frames, even for a very fast tap.
        let mut k = 0u8;
        if unsafe { libc::poll(&mut event, 1, 0) } > 0 {
            if unsafe { libc::read(0, (&mut k as *mut u8).cast(), 1) } != 1 {
                return Ok(());
            }
            if let Some(key) = key(k & 127) {
                if k & 128 == 0 {
                    vm.keypad_mut().press(key);
                } else {
                    vm.keypad_mut().release(key);
                }
            }
        }
        vm.run_frame();
        match vm.halt() {
            Some(HaltReason::Quit) => return Ok(()),
            Some(reason) => {
                eprintln!("MRE: {reason:?}");
                return Err(52);
            }
            None => {}
        }
        let pixels = vm.screen().pixels();
        if previous.as_slice() != pixels {
            previous.clear();
            previous.extend_from_slice(pixels);
            for (dest, &src) in rgb.chunks_exact_mut(3).zip(pixels.iter()) {
                let r = (src >> 11) as u8;
                let g = ((src >> 5) & 63) as u8;
                let b = (src & 31) as u8;
                dest[0] = (r << 3) | (r >> 2);
                dest[1] = (g << 2) | (g >> 4);
                dest[2] = (b << 3) | (b >> 2);
            }
            if out.write_all(&rgb).and_then(|_| out.flush()).is_err() {
                return Ok(());
            }
        }
        next += period;
        let now = Instant::now();
        if next > now {
            std::thread::sleep(next - now);
        } else {
            next = now;
        }
    }
}

fn main() {
    let check = std::env::args().nth(1).as_deref() == Some("--check");
    if unsafe { libc::geteuid() } == 0 {
        let limit = libc::rlimit {
            rlim_cur: 128 << 20,
            rlim_max: 128 << 20,
        };
        let files = libc::rlimit {
            rlim_cur: 8 << 20,
            rlim_max: 8 << 20,
        };
        unsafe {
            let parent = libc::getppid();
            if libc::chroot(b"/ct07-system/ct07-mre/saves\0".as_ptr().cast()) != 0
                || libc::chdir(b"/\0".as_ptr().cast()) != 0
                || libc::setrlimit(libc::RLIMIT_AS, &limit) != 0
                || libc::setrlimit(libc::RLIMIT_FSIZE, &files) != 0
                || libc::setgroups(0, std::ptr::null()) != 0
                || libc::setgid(11004) != 0
                || libc::setuid(11004) != 0
                || libc::prctl(libc::PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) != 0
                || libc::prctl(libc::PR_SET_PDEATHSIG, libc::SIGKILL) != 0
                || libc::getppid() != parent
            {
                std::process::exit(53);
            }
        }
    } else if !check {
        std::process::exit(53);
    }
    let mut data = Vec::new();
    let file = unsafe { File::from_raw_fd(3) };
    if file
        .take(16 * 1024 * 1024 + 1)
        .read_to_end(&mut data)
        .is_err()
        || data.len() > 16 * 1024 * 1024
    {
        std::process::exit(51);
    }
    // Some GCC MRE packages leave e_machine unset. Require the ARM EABI5 flags
    // and a VXP resource section before identifying these for the interpreter.
    if data.starts_with(b"\x7fELF\x01\x01\x01")
        && data.len() >= 52
        && data[18..20] == [0, 0]
        && data[39] == 5
        && data.windows(8).any(|s| s == b".vm_res\0")
    {
        data[18] = 40;
    }
    if let Err(code) = run(&data, check) {
        std::process::exit(code);
    }
}
