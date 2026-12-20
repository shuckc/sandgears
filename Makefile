OPENSCAD ?= openscad
IMGSIZE  ?= 1600,1000
# The image cameras are fixed (target x,y,z, rotation, distance) for a tight crop, rather than --viewall, which leaves a
# wide margin. They aim at the middle of each model's bounding box: re-aim them if the layout or assembly changes size.

PARTS  := pinion ring_gear base bracket top_plate center_pinion arm carriage bearing_seat cone test_coupon
STLS   := $(PARTS:%=stl/%.stl) stl/print_layout.stl stl/assembly.stl
IMAGES := images/assembly.png images/print_layout.png
SRC    := config.scad $(wildcard parts/*.scad)

.PHONY: all stl images check clean
all: stl images
stl: $(STLS)
images: $(IMAGES)

stl/%.stl: parts/%.scad $(SRC)
	@mkdir -p stl
	$(OPENSCAD) -o $@ $<

stl/print_layout.stl: print_layout.scad $(SRC)
	@mkdir -p stl
	$(OPENSCAD) -o $@ $<

# The whole assembly as one STL, checked in so GitHub can show it in its 3D viewer. Binary, with 4 points per gear
# tooth flank instead of BOSL2's 16 ($$gear_steps): the herringbone teeth are most of the triangles, and this takes
# the file from 4.1 to 2.5 MB with no visible difference. The printable parts' STLs keep the full profile.
stl/assembly.stl: assembly.scad placed.scad $(SRC)
	@mkdir -p stl
	$(OPENSCAD) -o $@ --export-format binstl -D '$$gear_steps=4' $<

images/assembly.png: assembly.scad $(SRC)
	@mkdir -p images
	$(OPENSCAD) -o $@ --render --camera=5,0,28,60,0,25,450 \
		--projection=p --imgsize=$(IMGSIZE) --colorscheme=Tomorrow $<

images/print_layout.png: print_layout.scad $(SRC)
	@mkdir -p images
	$(OPENSCAD) -o $@ --render --camera=160,-86,0,0,0,0,900 \
		--projection=o --imgsize=1420,1000 --colorscheme=Tomorrow $<

check: stl
	./scripts/check.sh

clean:
	rm -f stl/*.stl
	rm -rf images
