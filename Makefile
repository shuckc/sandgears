OPENSCAD ?= openscad
IMGSIZE  ?= 1600,1000

PARTS  := pinion ring_gear base bracket top_plate center_pinion arm carriage bearing_seat cone test_coupon
STLS   := $(PARTS:%=stl/%.stl) stl/print_layout.stl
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

images/assembly.png: assembly.scad $(SRC)
	@mkdir -p images
	$(OPENSCAD) -o $@ --render --autocenter --viewall --camera=0,0,0,60,0,25,0 \
		--projection=p --imgsize=$(IMGSIZE) --colorscheme=Tomorrow $<

images/print_layout.png: print_layout.scad $(SRC)
	@mkdir -p images
	$(OPENSCAD) -o $@ --render --autocenter --viewall --camera=0,0,0,0,0,0,0 \
		--projection=p --imgsize=$(IMGSIZE) --colorscheme=Tomorrow $<

check: stl
	./scripts/check.sh

clean:
	rm -f stl/*.stl
	rm -rf images
