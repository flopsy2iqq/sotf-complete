//! Reads which functions an x64 DLL exports and imports.
//!
//! Windows looks for hid.dll in the game folder first, and the game does not start
//! when a function it needs is missing there. So the installer compares what the
//! game's own UnityPlayer.dll asks for with what the mod's hid.dll offers.

struct Image<'a> {
    bytes: &'a [u8],
    /// Address, size and place in the file of every section.
    sections: Vec<(u32, u32, u32)>,
    directories: usize,
    directory_count: u32,
}

fn u16_at(bytes: &[u8], at: usize) -> Option<u16> {
    Some(u16::from_le_bytes(bytes.get(at..at.checked_add(2)?)?.try_into().ok()?))
}

fn u32_at(bytes: &[u8], at: usize) -> Option<u32> {
    Some(u32::from_le_bytes(bytes.get(at..at.checked_add(4)?)?.try_into().ok()?))
}

fn u64_at(bytes: &[u8], at: usize) -> Option<u64> {
    Some(u64::from_le_bytes(bytes.get(at..at.checked_add(8)?)?.try_into().ok()?))
}

impl<'a> Image<'a> {
    fn new(bytes: &'a [u8]) -> Option<Image<'a>> {
        const PE32_PLUS: u16 = 0x20B;
        if bytes.get(..2)? != b"MZ" {
            return None;
        }
        let pe = u32_at(bytes, 0x3C)? as usize;
        if bytes.get(pe..pe + 4)? != b"PE\0\0" {
            return None;
        }
        let optional = pe + 24;
        if u16_at(bytes, optional)? != PE32_PLUS {
            return None;
        }
        let table = optional + u16_at(bytes, pe + 20)? as usize;
        let sections = (0..u16_at(bytes, pe + 6)? as usize)
            .map(|i| {
                let at = table + 40 * i;
                let size = u32_at(bytes, at + 8)?.max(u32_at(bytes, at + 16)?);
                Some((u32_at(bytes, at + 12)?, size, u32_at(bytes, at + 20)?))
            })
            .collect::<Option<Vec<_>>>()?;
        Some(Image { bytes, sections, directories: optional + 112, directory_count: u32_at(bytes, optional + 108)? })
    }

    /// The address of a data directory; 0 when the image has none.
    fn directory(&self, index: u32) -> Option<u32> {
        if index >= self.directory_count {
            return Some(0);
        }
        u32_at(self.bytes, self.directories + 8 * index as usize)
    }

    fn offset(&self, address: u32) -> Option<usize> {
        let (start, _, raw) = self.sections.iter().find(|(start, size, _)| address >= *start && address - start < *size)?;
        Some((address - start) as usize + *raw as usize)
    }

    fn name(&self, address: u32) -> Option<String> {
        let rest = self.bytes.get(self.offset(address)?..)?;
        let end = rest.iter().take(512).position(|b| *b == 0)?;
        Some(String::from_utf8_lossy(&rest[..end]).into_owned())
    }
}

/// The names a DLL exports. `None` when the bytes are no x64 image.
pub fn exports(bytes: &[u8]) -> Option<Vec<String>> {
    let image = Image::new(bytes)?;
    let directory = image.directory(0)?;
    if directory == 0 {
        return Some(Vec::new());
    }
    let at = image.offset(directory)?;
    let count = u32_at(bytes, at + 24)?;
    if count > 65536 {
        return None;
    }
    let names = image.offset(u32_at(bytes, at + 32)?);
    (0..count as usize).map(|i| image.name(u32_at(bytes, names? + 4 * i)?)).collect()
}

/// The names an image imports from `dll`. `None` when the bytes are no x64 image.
pub fn imports_from(bytes: &[u8], dll: &str) -> Option<Vec<String>> {
    const BY_ORDINAL: u64 = 1 << 63;
    let image = Image::new(bytes)?;
    let directory = image.directory(1)?;
    if directory == 0 {
        return Some(Vec::new());
    }
    let mut out = Vec::new();
    let start = image.offset(directory)?;
    for i in 0..4096 {
        let at = start + 20 * i;
        let module = u32_at(bytes, at + 12)?;
        if module == 0 {
            break;
        }
        if !image.name(module)?.eq_ignore_ascii_case(dll) {
            continue;
        }
        let lookup = match u32_at(bytes, at)? {
            0 => u32_at(bytes, at + 16)?,
            table => table,
        };
        let table = image.offset(lookup)?;
        for k in 0..65536 {
            let entry = u64_at(bytes, table + 8 * k)?;
            if entry == 0 {
                break;
            }
            if entry & BY_ORDINAL == 0 {
                // Two bytes of a hint come before the name.
                out.push(image.name((entry as u32).checked_add(2)?)?);
            }
        }
    }
    Some(out)
}
