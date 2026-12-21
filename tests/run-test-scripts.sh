# run all of the scripts in `/scripts` to make sure they all run without error
for filename in scripts/*; do scribble ${filename}; done