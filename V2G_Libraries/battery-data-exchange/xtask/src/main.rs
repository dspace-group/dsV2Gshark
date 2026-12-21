//! Automation of some commonly used tasks.
//! See here for more details on xtask: <https://github.com/matklad/cargo-xtask>

use std::env::{self, consts};
use std::fs;
use std::path::{Path, PathBuf};
use std::process::Command;

const LUA_CONFIG: &str = include_str!("../../../../lua-versions.conf");

fn main() {
    let args: Vec<String> = env::args().collect();

    let task = match args.get(1).map(String::as_str) {
        Some("check") => check,
        Some("ci") => ci,
        Some("ci-cross-win") => ci_cross_win,
        _ => usage(),
    };
    let selection = match &args[2..] {
        [] => "",
        [selection] => selection,
        _ => usage(),
    };

    let cross = args[1] == "ci-cross-win";
    let platform = if cross { "windows" } else { consts::OS };
    let builds = lua_builds(LUA_CONFIG, platform, selection).unwrap_or_else(|error| {
        eprintln!("{error}");
        std::process::exit(1);
    });
    run(Command::new("cargo").args(["fmt", "--all", "--check"]));
    for build in builds {
        let cargo = LuaCargo::new(&build, cross);
        task(&cargo);
        if args[1] == "check" {
            continue;
        }
        let library = if cross {
            PathBuf::from("target/x86_64-pc-windows-gnu/release/battery_data_exchange.dll")
        } else {
            let (prefix, suffix) = (consts::DLL_PREFIX, consts::DLL_SUFFIX);
            PathBuf::from(format!(
                "target/release/{prefix}battery_data_exchange{suffix}"
            ))
        };
        let dist = Path::new("target/dist");
        fs::create_dir_all(dist).unwrap();
        fs::copy(library, dist.join(&build.filename)).unwrap();
    }
}

fn usage() -> ! {
    eprintln!("Usage: cargo xtask <check|ci|ci-cross-win> [lua<ABI>|all]");
    std::process::exit(1);
}

fn run(cmd: &mut Command) {
    let status = cmd.status().unwrap();
    if !status.success() {
        std::process::exit(status.code().unwrap_or(1));
    }
}

/// Run clippy and unit tests for one Lua version
fn check(cargo: &LuaCargo) {
    run(cargo
        .cmd("clippy")
        .args(["--", "-W", "clippy::pedantic", "-D", "warnings"]));
    run(cargo.cmd("test").arg("--all-targets"));
}

/// Complete CI workflow with
///  - format check
///  - unit tests
///  - clippy
///  - build
fn ci(cargo: &LuaCargo) {
    check(cargo);
    run(cargo.cmd("build").arg("--release"));
}

/// Complete CI workflow with cross compilation for Windows
fn ci_cross_win(cargo: &LuaCargo) {
    check(cargo);
    run(cargo
        .cmd("build")
        .args(["--target", "x86_64-pc-windows-gnu", "--release"]));
}

#[derive(Debug, PartialEq, Eq)]
struct LuaBuild<'a> {
    abi: String,
    dll: &'a str,
    filename: String,
}

fn lua_builds<'a>(
    config: &'a str,
    platform: &str,
    selection: &str,
) -> Result<Vec<LuaBuild<'a>>, String> {
    let ext = match platform {
        "windows" => "dll",
        "linux" | "macos" => "so",
        _ => return Err(format!("Unsupported Lua platform: {platform}")),
    };
    let mut rows = config
        .lines()
        .map(|line| line.split_once('#').map_or(line, |(row, _)| row).trim())
        .filter(|line| !line.is_empty());
    let default = rows
        .next()
        .and_then(|line| line.split_whitespace().nth(1))
        .expect("Missing default in lua-versions.conf");
    let mut builds = Vec::new();
    for row in rows {
        let fields: Vec<_> = row.split_whitespace().collect();
        let [version, _, platforms, _, dll, battery, _] = fields[..] else {
            panic!("Invalid row in lua-versions.conf: {row}");
        };
        let supported = match battery {
            "yes" => true,
            "no" => false,
            _ => {
                return Err(format!(
                    "Invalid battery support in lua-versions.conf: {row}"
                ));
            }
        };
        if !supported || !platforms.split(',').any(|entry| entry == platform) {
            continue;
        }
        let suffix = version.replace('.', "");
        let abi = format!("lua{suffix}");
        if selection == "all" || selection == abi || (selection.is_empty() && version == default) {
            builds.push(LuaBuild {
                abi,
                dll: if platform == "windows" { dll } else { "" },
                filename: format!("battery_data_exchange_{suffix}.{ext}"),
            });
        }
    }
    if builds.is_empty() {
        return Err(format!(
            "Unsupported Lua selection for {platform}: {selection}"
        ));
    }
    Ok(builds)
}

struct LuaCargo {
    abi: String,
    wireshark_dir: PathBuf,
    custom_dll_stem: Option<String>,
    import_dir: PathBuf,
    cross: bool,
}

impl LuaCargo {
    fn new(build: &LuaBuild<'_>, cross: bool) -> Self {
        let wireshark_dir = std::path::absolute(
            env::var_os("WIRESHARK_DIR").unwrap_or_else(|| r"C:\Program Files\Wireshark".into()),
        )
        .unwrap();
        // mlua links lua5x.dll by default; MSVC needs an import library for other names.
        let custom_dll_stem = build
            .dll
            .strip_suffix(".dll")
            .filter(|&name| name != build.abi)
            .map(str::to_owned);
        let import_dir = std::path::absolute(Path::new("target/import").join(&build.abi)).unwrap();
        if let Some(name) = custom_dll_stem
            .as_deref()
            .filter(|_| cfg!(target_env = "msvc"))
        {
            fs::create_dir_all(&import_dir).unwrap();
            run(Command::new("gendef")
                .current_dir(&import_dir)
                .arg(wireshark_dir.join(build.dll)));
            run(Command::new("dlltool").current_dir(&import_dir).args([
                "-m",
                "i386:x86-64",
                "-d",
                &format!("{name}.def"),
                "-l",
                &format!("{name}.lib"),
            ]));
        }
        Self {
            abi: build.abi.clone(),
            wireshark_dir,
            custom_dll_stem,
            import_dir,
            cross,
        }
    }

    fn cmd(&self, subcommand: &str) -> Command {
        let mut cmd = Command::new("cargo");
        cmd.arg(subcommand)
            .args(["--locked", "--no-default-features", "--features"])
            .arg(format!("mlua/{}", self.abi));
        if cfg!(windows) && subcommand == "test" {
            let path = env::var_os("PATH").unwrap_or_default();
            let paths = std::iter::once(self.wireshark_dir.clone()).chain(env::split_paths(&path));
            cmd.env("PATH", env::join_paths(paths).unwrap());
        }
        let cross_build = self.cross && subcommand == "build";
        if let Some(stem) = self
            .custom_dll_stem
            .as_deref()
            .filter(|_| cfg!(windows) || cross_build)
        {
            let dir = if cfg!(target_env = "msvc") && !cross_build {
                &self.import_dir
            } else {
                &self.wireshark_dir
            };
            cmd.env("LUA_LIB_NAME", stem).env("LUA_LIB", dir);
        }
        cmd
    }
}
