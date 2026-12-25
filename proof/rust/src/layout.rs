//! Prints where this library's compiler put each member and function, as `weivel-library layout` writes them.

#![allow(dead_code)]

mod sized;
mod table;

use std::mem::{offset_of, size_of};
use table::{Count, Listener, Refusal, Table, Weight};

fn size_of_member<S, M>(_: fn(&S) -> &M) -> usize {
    size_of::<M>()
}

macro_rules! print_struct {
    ($type:ty, $name:literal, members: [$($member:ident)*], operations: [$($operation:ident)*]) => {
        println!("struct {} {}", $name, size_of::<$type>());
        $(println!(
            "member {} {} {} {}",
            $name,
            stringify!($member),
            offset_of!($type, $member),
            size_of_member(|held: &$type| &held.$member)
        );)*
        $(println!("operation {} {} {}", $name, stringify!($operation), offset_of!($type, $operation));)*
    };
}

fn main() {
    print_struct!(Count, "words_count",
        members: [size words longest lengths length_count storage shortest], operations: []);
    print_struct!(Weight, "words_weight", members: [narrow wide negative real place name], operations: []);
    print_struct!(Refusal, "words_refusal", members: [size detail fix storage], operations: []);
    print_struct!(Table, "words_table", members: [size context],
        operations: [count add raise name_order begins ends letter tell release_count release_refusal]);
    print_struct!(Listener, "words_listener", members: [size context], operations: [hear finish]);
}
