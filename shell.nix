
{ pkgs ? import <nixpkgs> {} }:

pkgs.mkShell {
  buildInputs = with pkgs; [
    gcc-arm-embedded
    pkgsCross.armv7l-hf-multiplatform.stdenv.cc
  ];
}
