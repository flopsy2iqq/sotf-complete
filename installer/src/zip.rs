//! Writes a zip archive without compression: logs are small, and a format this
//! simple can be read here in full.

use crate::win32::Time;

pub struct Archive {
    time: u32,
    body: Vec<u8>,
    directory: Vec<u8>,
    count: u16,
}

pub fn crc32(bytes: &[u8]) -> u32 {
    !bytes.iter().fold(u32::MAX, |crc, byte| {
        (0..8).fold(crc ^ u32::from(*byte), |crc, _| if crc & 1 != 0 { crc >> 1 ^ 0xEDB8_8320 } else { crc >> 1 })
    })
}

impl Archive {
    pub fn new((year, month, day, hour, minute, second): Time) -> Archive {
        let date = u32::from(year.saturating_sub(1980)) << 9 | u32::from(month) << 5 | u32::from(day);
        let clock = u32::from(hour) << 11 | u32::from(minute) << 5 | u32::from(second) / 2;
        Archive { time: date << 16 | clock, body: Vec::new(), directory: Vec::new(), count: 0 }
    }

    /// `name` uses forward slashes.
    pub fn add(&mut self, name: &str, bytes: &[u8]) {
        let size = u32::try_from(bytes.len()).expect("the collector limits what it reads");
        let at = self.body.len() as u32;
        // The part both headers share: version 2.0, names in UTF-8, stored.
        let mut common = Vec::new();
        for part in [20u16, 0x0800, 0] {
            common.extend(part.to_le_bytes());
        }
        for part in [self.time, crc32(bytes), size, size] {
            common.extend(part.to_le_bytes());
        }
        common.extend((name.len() as u16).to_le_bytes());
        common.extend(0u16.to_le_bytes());

        self.body.extend(b"PK\x03\x04");
        self.body.extend(&common);
        self.body.extend(name.as_bytes());
        self.body.extend(bytes);

        self.directory.extend(b"PK\x01\x02");
        self.directory.extend(20u16.to_le_bytes());
        self.directory.extend(&common);
        // No comment, first disk, no attributes.
        self.directory.extend([0u8; 10]);
        self.directory.extend(at.to_le_bytes());
        self.directory.extend(name.as_bytes());
        self.count += 1;
    }

    pub fn finish(self) -> Vec<u8> {
        let mut out = self.body;
        let start = out.len() as u32;
        out.extend(&self.directory);
        out.extend(b"PK\x05\x06");
        out.extend([0u8; 4]);
        out.extend(self.count.to_le_bytes());
        out.extend(self.count.to_le_bytes());
        out.extend((self.directory.len() as u32).to_le_bytes());
        out.extend(start.to_le_bytes());
        out.extend([0u8; 2]);
        out
    }
}
