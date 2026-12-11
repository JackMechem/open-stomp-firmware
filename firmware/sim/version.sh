# version.mk's VERSION and BUILD, for sim/build.sh
VERSION=$(sed -n 's/^VERSION *= *//p' version.mk); BUILD=$(sed -n 's/^BUILD *= *//p' version.mk)
MAJOR=${VERSION%%.*}; r=${VERSION#*.}; MINOR=${r%%.*}; PATCH=${r#*.}
