//! Flash an image the way the app does, from the command line (for testing):
//!   cargo run --example flash -- /dev/ttyUSB0 firmware/protection-scanner-v0.6-dev.bin
fn main() {
    let args: Vec<String> = std::env::args().collect();
    if args.len() != 3 {
        eprintln!("usage: flash <port> <image.bin>");
        std::process::exit(2);
    }
    let data = std::fs::read(&args[2]).expect("read image");
    let mut last = "";
    let result = protection_scanner_lib::flash::flash(&args[1], &[data], &mut |stage, done, total| {
        if stage != last || done == total {
            eprintln!("{stage} {done}/{total}");
            last = stage;
        }
    });
    match result {
        Ok(msg) => println!("{msg}"),
        Err(e) => {
            eprintln!("{e}");
            std::process::exit(1);
        }
    }
}
