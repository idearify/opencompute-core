use occ::{LaunchConfig, Runtime};
use std::ffi::c_void;

const VEC_ADD_IR: &str = r#"OCC_IR_V1
KERNEL vec_add(a, b, out, n)
  LET gid = GLOBAL_ID_X
  IF_GE gid n RET
  LOAD r0 a gid
  LOAD r1 b gid
  ADD r2 r0 r1
  STORE out gid r2
END
"#;

fn main() -> occ::Result<()> {
    let rt = Runtime::init()?;
    let info = rt.device_info(0)?;
    println!("OCC Rust using provider: {} ({})", info.provider_id, info.implementation_tag);

    let dev = rt.create_device(0)?;
    let stream = dev.create_stream()?;

    let mut n: u32 = 256;
    let a: Vec<f32> = (0..n).map(|i| i as f32).collect();
    let b: Vec<f32> = (0..n).map(|i| (i * 2) as f32).collect();
    let mut out = vec![0.0f32; n as usize];

    let mut d_a = dev.alloc::<f32>(n as usize)?;
    let mut d_b = dev.alloc::<f32>(n as usize)?;
    let mut d_out = dev.alloc::<f32>(n as usize)?;

    d_a.copy_from_slice(&stream, &a)?;
    d_b.copy_from_slice(&stream, &b)?;

    let module = dev.load_module("occ.ir.v1", VEC_ADD_IR.as_bytes())?;
    let kernel = module.kernel("vec_add")?;

    let mut args = [
        d_a.as_arg_ptr(),
        d_b.as_arg_ptr(),
        d_out.as_arg_ptr(),
        (&mut n as *mut u32) as *mut c_void,
    ];
    unsafe { kernel.launch(&stream, LaunchConfig::linear(n, 64), &mut args)? };

    d_out.copy_to_slice(&stream, &mut out)?;
    stream.synchronize()?;

    assert!((out[10] - 30.0).abs() < 1e-5);
    println!("vec_add OK: out[10] = {}", out[10]);
    Ok(())
}
