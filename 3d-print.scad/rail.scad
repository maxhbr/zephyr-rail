mode="develop"; // [ "print", "develop", "assembly", "carriageToClampV2", "motorAdapterFlangeF3", "pcbMount", "pcbDoubleMount", "feetArcaSwiss", "ball_base_mount" , "ringclamp", "ofenrohr" ]

$fn=100;

module mirror_horizontally() {
  children();
  mirror([1,0,0]) children();
}

module mirror_vertically() {
  children();
  mirror([0,1,0]) children();
}

module mirror_both_directions() {
  mirror_vertically() mirror_horizontally() children();
}

module rotate_four_fold() {
  children();
  rotate([0,0,90]) children();
  rotate([0,0,180]) children();
  rotate([0,0,270]) children();
}

module m3screw(h=10,dh=4, addD=0) {
  cylinder(d=3.5,h=h,$fn=100);
  translate([0,0,dh]) cylinder(d=6+addD,h=h,$fn=100);
}

module m4screw(h=10,addH=0, addD=0) {
  cylinder(d=4.6,h=h,$fn=100);
  translate([0,0,h]) cylinder(d=8+addD,h=addH,$fn=100);
}

module m5screw(h=10) {
  cylinder(d=5.6,h=h,$fn=100);
}

module insert(d,h) {
  translate([0,0,-h])
  cylinder(d=d+0.1,h=h,$fn=100);
}

module m3insert(addH=0) {
  insert(4,5.7+addH);
}

module m4insert(addH=0) {
  insert(5.6,9.1+addH);
}

module m5insert(addH=0) {
  insert(6.4,9.5+addH);
}
module m5insertShort(addH=0) {
  insert(6.4,5.8+addH);
}

module m5hexNut() {
  m5screw();
  translate([0,0,-4])
  cylinder(h=4,d=9,$fn=6);
  translate([0,0,-8])
  cylinder(h=4,d1=12,d2=9,$fn=6);
}

module quarterInchInsert(addH=0) {
  insert(8,12.7+addH);
}

module clamp() {
  difference() {
    union() {
      cylinder(d=60, h=14.5);
      translate([0,0,5]) rotate([-90,0,0]) cylinder(d=5, h=40);
      translate([0,35,5]) rotate([-90,0,0]) cylinder(d=14, h=15);
    }
    hull() mirror_horizontally() translate([100,0,10.5]) cylinder(d1=40, d2=30, h=10);
  }
}

module carriageToClamp(){
  holeXDist = 25;
  holeYDist = 30;
  clampDiameter = 60;
  clampHoleRadius = 20.5;
  clampHeight = 38.5 - 26 + 4;
  baseHeight = 4;
  render()
  mirror_horizontally() {
    intersection() {
      difference() {
        union() {
          intersection () {
            hull() {
                translate([holeXDist/2,holeYDist/2,0]) hull() {
                  cylinder(d=20-4, h=baseHeight, $fn=6);
                  cylinder(d=20, h=baseHeight-2, $fn=6);
                }
                translate([holeXDist/2,-holeYDist/2,0])  hull() {
                  cylinder(d=20-4, h=baseHeight, $fn=6);
                  cylinder(d=20, h=baseHeight-2, $fn=6);
                }
            }
            hull() {
              translate([0,-40,1])
                cube([20,80,baseHeight]);
              translate([0,-40,0])
                cube([20-1,80,baseHeight]);
            }
          }
          translate([0,-20,0]) cube([10,40,baseHeight]);
          // /*rotate_four_fold()*/ hull() {
            //mirror_horizontally() {
              rotate_four_fold() hull() {
                translate([clampHoleRadius-5,0,0]) rotate([0,0,30]) cylinder(h=clampHeight,d=10, $fn=6);
                translate([clampHoleRadius,0,clampHeight - 2]) {
                  intersection() {
                    union() {
                      rotate([0,0,30]) cylinder(h=2,d=30, $fn=6);
                      translate([-clampHoleRadius,0,0]) difference() {
                        cylinder(d=25,h=2,$fn=100);
                        cylinder(d=23,h=2,$fn=100);
                      }
                    }
                    cube([30,19,20], center=true);
                  }
                }
              }
           // }
          //}

          rotate_four_fold() hull() {
            translate([-10,-2.5,clampHeight]) cube([20,5,1]);
            translate([-10,-1.5,0]) cube([20,3,1]);
          }
        }

        mirror_both_directions() translate([holeXDist/2,holeYDist/2,0]) m4screw(h=baseHeight,addH=0);
        // hull() { translate(t + [0,0,clampHeight-9.5]) m5insert(); translate(t) cylinder(d=13, h=1, $fn=100); }
        rotate_four_fold() translate([clampHoleRadius,0,clampHeight]) m5insert();
        rotate([0,0,360/16]) cylinder(d=18, h=baseHeight, $fn=8);
        rotate([0,0,360/8]) translate([0,0,baseHeight]) cylinder(d1=24,d2=0,h=clampHeight-baseHeight -1, $fn=4);
      }
      cylinder(d=clampDiameter, h=clampHeight+10);
    }


    translate([0,0,clampHeight-2]) {
      difference() {
        intersection() {
          cylinder(d=clampDiameter, h=2);
          cube([100,100,100]);
        }
        cylinder(d=clampDiameter-8, h=2);
      }
    }

  }
}

module carriageToClampV2(){
  holeXDist = 25;
  holeYDist = 30;
  clampDiameter = 60;
  clampHoleRadius = 20.5;
  clampHeight = 38.5 - 26 + 4 - 7;
  baseHeight = 5;
  render()
  mirror_both_directions()
  difference() {
    union() {
      hull () {
        mirror_both_directions() 
        translate([holeXDist/2,holeYDist/2,baseHeight/2]) { 
          hull() {
            cube([10,20-2,baseHeight], center=true);
            cube([10-2,20,baseHeight], center=true);
          }
          rotate([0,0,30]) cylinder(d=18, h=baseHeight, center=true, $fn=6);
        }
        translate([0,0,clampHeight-1]) cylinder(d=clampDiameter, h=1, $fn=200);
        mirror_both_directions() rotate([0,0,4]) cylinder(d=46,h=1,$fn=6);
      }
      translate([0,0,clampHeight]) rotate_four_fold() hull() {
        translate([-9,-2.5,0]) cube([18,5,1]);
        translate([-10,-1.5,0]) cube([20,3,1]);
        translate([-8,-1.5,0]) cube([16,3,2]);
      }
    }
    mirror_both_directions() translate([holeXDist/2,holeYDist/2,0]) m4screw(h=baseHeight,addH=clampHeight, addD=4.5);
    rotate_four_fold() {
      translate([clampHoleRadius,0,clampHeight]) m5insertShort(addH=1);
      translate([clampHoleRadius,0,clampHeight-0.3]) cylinder(d1=10,d2=11,h=0.3);
      hull() {
        translate([clampHoleRadius,0,3]) cylinder(d=5.5, h=clampHeight); 
        translate([clampHoleRadius,0,1]) cylinder(d=2.5, h=clampHeight); 
      }
    }
    hull() {
      cube([15,20,2], center=true);
      cylinder(h=clampHeight-1, d1=10, d2=0);
    }
  }
}


module feetVslot() {
  holeXDist = 25;
  reailWidth = 50;
  render()
  mirror_horizontally() {
    difference() {
      union() {
        hull()
          translate([0,0,-9]) {
            hull() {
              translate([0,-15,2]) cube([25,30,9-4]);
              translate([0,-15+2,0]) cube([25,30-4,9]);
            }
            translate([30,0,0])
            hull() {
              cylinder(d=20, h=9-2, $fn=100);
              cylinder(d=20-2, h=9, $fn=100);
            }
          }
          translate([10,0,-9])
          intersection() {
            hull() {
              rotate([0,45,0]) translate([-3,-7,-3]) cube([6,14,6]);
              translate([-2,-10,0]) cube([4,20,2]);
            }
            translate([-10,-20,-2]) cube([20,40,2]);
          }
      }
      translate([holeXDist/2,0,0]) m4insert(addH=10);
      m5insertShort(addH=10);
      translate([30,0,-9]) m5screw();
    }
  }
}

module feetArcaSwiss() {
  holeXDist = 25;
  height = 9;
  render() 
  translate([0,40,0])
  mirror_vertically() 
  mirror_horizontally()
  translate([0,-40,0])
  render() {
    difference() {
      union() {
        hull() {
          translate([holeXDist/2,0,0]) {
            cylinder(d=15-2,h=height, $fn=8);
          }
          translate([0,-20,0]) hull() {
            difference() {
              cylinder(d=40-4, h=height, $fn=10);
              translate([0,-20+4,height]) cube([40,4,2], center=true);
            }
            cylinder(d=40, h=height-4, $fn=10);
          }
        }
        translate([holeXDist/2-10/2,0,0]) cube([10,40,height]);
        //translate([0,-10,0]) cube([10,50,2]);
        translate([0,-20,0]){
        }
        difference() {
          translate([-10,15,0]) cube([20,50/2,height]);
          translate([0,15,0]) cylinder(d=16, h=height,$fn=6);
        }
      }
      translate([holeXDist/2,0,height]) {
        m4insert();
        translate([0,0,-0.3])cylinder(d1=7.5,d2=8.5,h=0.3);
      }
      translate([0,40,0]) hull() {
        translate([0,0,height]) cube([15,40,2], center=true);
        translate([0,-2,height+2]) cube([19,44,4], center=true);
      }
      for(dy=[-20,40]) {
        translate([0,dy,0]) hull() {
          translate([0,0,height]) cube([8,80,2], center=true);
          translate([0,0,height+2]) cube([12,80,4], center=true);
        }
        //translate([0,dy,height]) m4insert();
        //translate([0,dy-10,height]) m4insert();
        //translate([0,dy+10,height]) m4insert();
        // translate([0,dy,0]) rotate([180,0,0]) m5insertShort(addH=10);
        translate([0,dy-12,0]) rotate([180,0,0]) m5insertShort(addH=10);
        translate([0,dy+12,0]) rotate([180,0,0]) m5insertShort(addH=10);
      }
      hull() {
        translate([holeXDist/2+10-10/2-3,10,(9-1)/2]) cube([10,30,1]);
        translate([holeXDist/2+10-10/2,6,(9-7)/2]) cube([10,34,7]);
      }
      mirror_horizontally() hull(){
        translate([11,-27,1]) cylinder(h=height, d=2, $fn=8);
        translate([11,-10,1]) cylinder(h=height, d=2, $fn=8);
        translate([14,-10,1]) cylinder(h=height, d=2, $fn=8);
      }

    }
  }
}

module motorAdapterFlangeF3() {
  height=7;
  width=49;
  depth=40;
  holeDistance=31;
  render()
  difference() {
    union() {
      translate([0,0,3.5])
        hull() {
          cube([width,depth-3,height],center=true);
          translate([0,1,0]) cube([width-3,depth+2,height],center=true);
          translate([0,-5,0]) cube([width+4,20,height],center=true);
          translate([0,-3,0]) cube([width-20,depth,height],center=true);
        }
      // translate([-25,0,0]) {
      //   difference() {
      //     hull() {
      //       translate([0,0,1]) cylinder(h=5-2, r=9);
      //       cylinder(h=5, r=9-1);
      //       translate([0,-8,0]) {
      //         translate([0,0,1]) cylinder(h=5-2, r=9);
      //         cylinder(h=5, r=9-1);
      //       }
      //     }
      //     translate([-3,0,0]) hull() {
      //       cylinder(h=5, r=2);
      //       translate([0,-8,0]) cylinder(h=5, r=2);
      //     }
      //   }
      // }

      translate([0,-15,0]) cylinder(d=28+8,h=height-2, $fn=6);
    }
    cylinder(h=height, d=24);
    mirror_horizontally() {
      translate([1,1,0] * (holeDistance/2)) m3screw(addD=1.5);
      translate([1,-1,0] * (holeDistance/2)) m3screw(addD=1);
    }
    mirror_horizontally() {
      for(t=[[21.5,-1.5,0],[21.5,-11.5,0]]) {
        translate(t+[0,0,height]) m3insert(addH=10);
        translate(t+[0,0,height-0.3]) cylinder(d1=5.5,d2=6.5,h=0.3);
        //translate(t) cylinder(d=3.5,h=10);
      }
    }

    intersection() {
      translate([0,-32,0]) cylinder(d=28,h=height, $fn=6);
      translate([0,-15,0]) cylinder(d=28,h=height, $fn=6);
    }
  }

}

module pcbMountStalk(length=70, width=30) {
  halfWidth=width/2;
  hull() {
    translate([-5,halfWidth,0]) {
      cube([10,10-4,4], center=true);
      cube([10-4,10,4], center=true);
    }
    translate([-5-2,halfWidth-1,0]) cube([4,4,20]);
  }
  hull() {
    translate([-10-5/2,2,2]) cube([3,4,8], center=true);
    translate([-7,(width/2)+3,3]) cube([2,2,10], center=true);
  }
  color("red")
  hull() {
    translate([-5,halfWidth,0]) {
      cube([10,10-4,4], center=true);
      cube([10-4,10,4], center=true);
    }
    translate([-5, 15,0]) cube([8,8,4], center=true);
    translate([-10,0,0]) cube([8,8,4], center=true);
  }
  translate([-5-2,halfWidth-1,0]) {
    hull() {
      translate([-1,-0.5,length-20]) cube([6,3,24]);
      translate([-1,0.5,length-10]) cube([6,3,10]);
      translate([-1,-1.5,length-10]) cube([6,3,12]);
    }
    hull() {
      cube([4,4,length]);
      translate([-1,-0.5,0]) cube([6,3,length + 4]);
    }
    hull() {
      cube([4,4,length]);
      translate([1,0,-2]) cube([2,10,4]);
    }
    hull() {
      translate([-2,0,-2]) cube([8,4,4]);
      translate([1,0,-2]) cube([2,10,4]);
      translate([1,3,-2]) cube([2,2,8]);
    }
  }
            
}

module pcbMount(length=70, width=30, pcbOffset=-3) {
  holeDistance=24;
  rotateCenter=[0,20,0];
  rotation=7;
  render() 
  {
    translate([-30,0,0]) {
      difference() {
        union() {
          translate([30,0,0]) {
            translate([0,-35.5+11.5,0]) {
              translate([-35,0,0]) {
                hull() {
                  cube([55,4,14-0.5-3]);
                  cube([55-3,4,14-0.5]);
                }
                hull() {
                  cube([55-9,14,4]);
                  cube([55,14-9,4]);
                }
              }
            }
          }
          translate([0,-18,0]) rotate([0,0,45]) cube([10,15,4]);
          translate([-3,5,0]) rotate([0,0,45]) cube([8,4,4]);
          translate([-4,10+0.3,0]) {
            hull() {
              cube([9-2,5.5,4]);
              translate([0,2,0]) cube([9,5.5-2,4]);
            }
          color("orange")
            translate([5,5.5,0])
              hull() {
                cube([8,5.5,4]);
                translate([-1,1,0]) cube([10,5.5-2,4]);
              }
          }
          difference() {
              translate(-rotateCenter)
                rotate([0,0,-rotation])
                translate(rotateCenter)
            translate([0,pcbOffset,2]) 
              translate([0,width / 2 - 15,0])
                mirror_vertically(){
                  pcbMountStalk(length=length, width=width); 
                }
            translate([-20,-30-5,0]) cube([20,10,length]);
          }

            translate([0,pcbOffset,2]) 

              translate([-3,-15-2,0]) {
                hull() {
                  translate([0,0.5,0]) cube([7,2,7]);
                  translate([-1,0.5,0]) cube([1,2,40]);
                }
              }
          
            color("blue")
              translate(-rotateCenter)
                rotate([0,0,-rotation])
                translate(rotateCenter)
                translate([-5,width / 2 - 15 + pcbOffset,2])
                cube([5,width - 10,4], center=true);
        }
        translate([30,0,0]) {
          mirror_horizontally() translate([holeDistance/2,-20,9]) rotate([90,0,0]) {
            m3screw();
            translate([0,0,3]) hull() {
              cylinder(d1=10,d2=11,h=1);
              translate([0,5,0]) cylinder(d1=7,d2=8,h=1);
            }
          }
        }

        translate(-rotateCenter)
          rotate([0,0,-rotation])
          translate(rotateCenter)
        translate([-5,width / 2 - 15 + pcbOffset,2])
          minkowski() {
            union() {
              translate([0,0,length/2]) cube([1.6,width,length],center=true);
              translate([0,0,(length + 4)/2]) cube([1.6,width-3.5,length + 4],center=true);
              translate([0,0,(length + 4)+7]) mirror_vertically() translate([0,(width - 30)/2,0]) rotate([45,0,0]) cube([1.6,30,30],center=true);
            }
            sphere(r=0.4);
          }
        translate([-8+30,-24,0]) rotate([45,0,0]) translate([-10,-5,0]) cube([80,13,20],center=true);

        mirror([0,1,0]) {
          offset = min(- width + 12,- 22);
          translate([-8+30,offset,0]) rotate([45,0,0]) translate([-10,-5,0]) cube([80,13,15],center=true);
        }
      }
    }
  }
}


module bigPcbLeftMount() {
  mirror([1,0,0]) pcbMount(width=50, length=70, pcbOffset=-5);
}


module pcbDoubleMount() {
  pcbMount(width=40, length=60);
  bigPcbLeftMount();
}
module motorCoupling() {
  render()
  difference() {
    cylinder(h=25, d=19);
    cylinder(h=25, d=5);
    cube([20,20,25]);
  }
}

module ledMount() {
  holeDistance=24;
  render()
  difference() {
    hull() {
      mirror_horizontally() {
        translate([holeDistance/2,0,0]) {
          cylinder(d=10-2,h=4);
          cylinder(d=10,h=4-2);
        }
      }
    }
    mirror_horizontally() translate([holeDistance/2,0,0]) m3screw();
  }
}

module ball_base_mount() {
  hole2holeDist = 36;

  render()
  difference() {
    union() {
      translate([-(38-7)/2,-30,-4])
        hull() {
          cube([38-7,57,5]);
          translate([-3.5,0,3.5]) cube([38,57,1.5]);
        }
      translate([-20,-30,-4-3]) cube([40,60,3]);
      hull() {
        mirror_horizontally() translate([-17,31,-7]) cylinder(d=15, h=8);
      }
      //translate([-25,27,-7]) cube([50,13,8]);
      hull() {
        translate([0,20.8,-7]) cylinder(d=52,h=1.5);
        translate([0,20.8,-7]) cylinder(d=48,h=3);
      }
    }
    difference() {
      translate([-25/2,-26,-5]) cube([25,30,6]);
      translate([0,20.8,-7]) cylinder(d=52,h=10);
    }
    difference() {
      translate([0,20.8,-4]) hull() {
        cylinder(d1=20,d2=25,h=5);
        translate([0,20,0]) cylinder(d1=20,d2=25,h=5);
      }
    }
    translate([0,0,1])
      union() {
        m3insert(addH=7);
        translate([0,0,-0.3]) cylinder(d1=8,d2=9,h=0.3);
        mirror_horizontally() rotate([0,0,30]) translate([0,36,0]) {
          m3insert(addH=7);
          translate([0,0,-0.3]) cylinder(d1=8,d2=9,h=0.3);
        }
      }
  }
}


module ringclamp() {
  innerd=60;
  maxh=40;
  rotated=-75;
  render()
  difference() {
    union() {
      difference() {
        union() {
          hull() {
            cylinder(d=innerd+6, h=maxh-1);
            cylinder(d=innerd+6-1, h=maxh);
          }
          rotate([0,0,rotated])
            translate([innerd/2+4,0,0])
            rotate([0,0,-15])
            union() {
              translate([-5,-20,0]) cube([12,28,maxh]);
              translate([-5,-20,0]) cube([20,22,maxh]);
            }

          //translate([-5,-20-(innerd/2),40]) cube([10,30,40]);
        }
        union() {
          cylinder(d=innerd, h=maxh*2);
          hull() {
            translate([0,0,10]) cylinder(d=innerd, h=20);
            translate([0,0,13]) cylinder(d=innerd+2, h=14);
          }
          translate([0,0,maxh-1])
            hull() {
              translate([0,0,]) cylinder(d=innerd, h=33);
              translate([0,0,3]) cylinder(d=innerd+2, h=33-6);
            }
        }
        rotate([0,0,rotated]){
          translate([0,-1,0])
            cube([innerd,2,maxh]);
        
          translate([innerd/2-0.5,0,0])
            rotate([0,0,45])
            translate([-2,-2,0])
            cube([4,4,maxh]);
        }
        rotate([0,0,rotated])
          for(h=[7,maxh-7]) {
          translate([0,0,h])
            translate([innerd/2+6,0,0])
            rotate([0,0,-15])
            translate([0,-20,0]) {
              rotate([-90,0,0])
              cylinder(d=5,h=28);
              rotate([90,0,0])
              translate([0,0,10])
              m5insert(addH=10);
            }
        }
        
    }
      translate([0,-(innerd/2+20),0]){
        union() {
          translate([-(38-7)/2,0,0])
            hull() {
              translate([0,-5,0])
              cube([38-7,5,maxh+40]);
              translate([-3.5,-3.5-1.5,0]) cube([38,1.5,maxh+40]);
            }
          translate([-20,0]) cube([40,3,maxh+40]);
        }
      }
    }
    translate([0,-(innerd/2+20) -5,20])
      rotate([90,0,0]) {
        hull(){
          translate([0,0,-0.3]) cylinder(d=12,h=1);
          cylinder(d=16,h=1);
        }
        translate([0,0,-0.3]) quarterInchInsert(addH=3);
      }

    translate([0,-innerd/2-25,maxh-10])
      hull() {
        translate([-12,0,0]) cube([24,3,40]);
        translate([-14,-1,0]) cube([28,1,46]);
      }
  }
}

module ofenrohrDummy (extend = 35) {
  cylinder(h = 97+extend, d=69.5);
  translate([0,0,72]) cylinder(h = extend, d=80);
  translate([0,0,-30]) cylinder(h = 30, d=62);
  translate([0,0,97+extend]) cylinder(h = 70, d=65);
  translate([0,0,97+extend+70]) cylinder(h = 70, d=32);
};

module ofenrohrBand() {
  h=25;
  angle=70;
  angleWithGap=angle+4;
  holes=[7.5,17.5];
  render()
  difference() {
    intersection() {
      rotate([0,0,-90 + (angleWithGap/2)])
        rotate_extrude(angle=360-angleWithGap, convexity = 10, $fn = 100)
        translate([35, 0, 0])
            square([10,h]);
      translate([0,-5,0]) cylinder(d=83, h=h);
    }
    for(hole=holes) {
      translate([0,0,hole])
        mirror_horizontally()
        rotate([0,0,(angle/2)])
        translate([1,-40,0])
        rotate([90,0,90]) 
        {
          m4screw(h=5,addH=3, addD=1);
          hull() {
            translate([0,0,5]) m4screw(h=0,addH=100, addD=-1);
            translate([-15,0,5]) m4screw(h=0,addH=100, addD=-1);
            translate([0,10,5]) m4screw(h=0,addH=100, addD=-1);
          }
        }
    }
  }
}

module ofenrohrBase(h=70,qHoles=[],holes=[]) {
  basePlateHeight=10; /* 7 sufficient for inserts :( */
  dToCenter=54-basePlateHeight;
  angle=70;
  render()
  difference() {
    hull() {
      translate([0,-dToCenter,h/2]) cube([40,2,h], center=true);
      rotate([0,0,-90 - (angle/2)])
        rotate_extrude(angle=angle, convexity = 10, $fn = 100)
        translate([35, 0, 0])
            square([10,h]);
    }
    for (y=qHoles) {
      translate([0,-dToCenter - 1 + 3,y]) rotate([90,0,0]) m5hexNut();
      translate([0,-dToCenter - 1 + 3,h-y]) rotate([90,0,0]) m5hexNut();
    }
    for(hole=holes) {
      translate([0,0,hole])
        mirror_horizontally()
        rotate([0,0,(angle/2)])
        translate([1,-40,0])
        rotate([90,0,90])
        m4insert(addH=4);
      translate([0,0,h-hole])
        mirror_horizontally()
        rotate([0,0,(angle/2)])
        translate([1,-40,0])
        rotate([90,0,90])
        m4insert(addH=4);
    }
    cylinder(h = h, d=69.5);
  }
}

module ofenrohr70() {
  dToCenter=44;
  h=70;
  angle=70;
  // qHoles=[12, h/2, h-12];
  qHoles=[8, 21.5, h/2];
  holes=[7.5,17.5];
  ofenrohrBase(h, qHoles, holes);
}

module ofenrohr25() {
  dToCenter=44;
  h=25;
  angle=70;
  qHoles=[h/4];
  holes=[7.5];
  ofenrohrBase(h, qHoles, holes);
}

module ofenrohr_assembly() {
  ofenrohr70();
  ofenrohrBand();
  translate([0,0,45]) ofenrohrBand();
  translate([0,0,107]) ofenrohr25();
  translate([0,0,107]) ofenrohrBand();;
  if($preview) color("gray", 0.5) ofenrohrDummy();
}

module ofenrohr() {
  translate([0,50,0]) ofenrohrBand();
  translate([50,30,0]) rotate([0,0,180]) ofenrohrBand();
  translate([-50,30,0]) rotate([0,0,180]) ofenrohrBand();

  rotate([90,0,0]) translate([50,45,20]) ofenrohr70();
  rotate([90,0,0]) translate([-50,45,20]) ofenrohr25();

  if ($preview) {
    color("lightblue") {
      render()
      difference() {
        cube([250,250,2], center=true);
        cube([248,248,3], center=true);
      }
    }
    translate([200,0,0]) ofenrohr_assembly();
  }
}

module assembly_view() {
  translate([0,88+25,26]) carriageToClampV2();

  translate([0,220+7,16]) rotate([90,0,0]) motorAdapterFlangeF3();

  translate([0,150+10-4,16]) rotate([-90,0,0]) pcbDoubleMount();

  //translate([0,5,35.5 + 0.5]) ledMount();

  translate([0,45,-9]) feetArcaSwiss();

  if ($preview) {
    railStl="./HiWin-KK5002P/KK5002P150A1F00SA_FILE_1.stl";
    color("lightgray",0.8) import(railStl, convexity=3);

    color("gray",0.8) translate([-3,260,16]) rotate([90,0,0]) import("./motors/NEMA_17.stl", convexity=3);
    color("darkgray") translate([0,220-11,16]) rotate([90,0,0]) motorCoupling();
    color("gray") translate([-20,0,-19]) scale([1,4/3,1]) rotate([90,0,180]) import("./arcaswiss/150mm_Arcaswiss_Style_Rail.stl", convexity=3);

    color("darkgray") render() translate([0,88+25,26]+[0,0,16.5-7]) {
      intersection() {
        rotate([0,0,90]) clamp();
        translate([-50,0,0]) cube([100,100,100],center=true);
      }
    }
    color("gray", 0.2) translate([-20,20,46]) rotate([90,0,180]) import("./arcaswiss/150mm_Arcaswiss_Style_Rail.stl", convexity=3);
  }
  // translate([0,160,101]) rotate([90,0,0]) ofenrohr_assembly();
}

module print_view() {
  translate([0,-10,0]) carriageToClampV2();
  // translate([52,0,0]) rotate([180,0,90]) feetVslot();
  // translate([-52,0,0]) rotate([180,0,90]) feetVslot();
  translate([40,50,0]) motorAdapterFlangeF3();
  translate([-30,10,0]) rotate([0,0,-90]) pcbMount();
  translate([-70,60,0]) rotate([0,0,-135]) pcbDoubleMount();
  translate([70,0,0]) rotate([0,0,0]) bigPcbLeftMount();
  translate([0,-65,0])
  rotate([0,0,90])
  translate([0,-40,0]) feetArcaSwiss();
  if ($preview) {
    color("lightblue") {
      render()
      difference() {
        cube([250,250,2], center=true);
        cube([248,248,3], center=true);
      }
    }
  }
}


if (mode == "assembly") {
  assembly_view();
} else if (mode == "develop") {
  translate([-400,0,0])
  if ($preview) {

    translate([0,0,-40]) {
      color("gray",0.8)
        translate([0,45-10,-19]) 
        rotate([0,90,90])
        import("./vslot/Master_20_x_80_V_Slot_small.stl", convexity=3);
      translate([0,0,-9]) rotate([-90,0,0]) translate([-40,0,0]) import("./vslot/80x20_vslot_endcap.stl", convexity=3);
    }
    translate([0,45,-40]) feetVslot();
    translate([0,45+80,-40]) mirror([0,1,0]) feetVslot();

  }



  assembly_view();
  translate([300,0,0]) print_view();
  translate([300,200,0]) ball_base_mount();
  translate([300,350,0]) ringclamp();
  translate([190,350,0]) import("Sony-90mm-Ringclamp/Sony-90mm-Ringclamp (Meshed).stl", convexity=3);

  if ($preview) {
    translate([-200,0,0])
    color("lightblue") {
      translate([0,130,0]) {
        render() difference() {
          carriageToClampV2();
          cube([100,100,100]);
          rotate([0,0,45]) cube([100,100,100]);
          translate([-100,-120,0]) cube([100,100,100]);
        }
      }
      translate([0,0,0]) {
        render() difference() {
          feetArcaSwiss();
          translate([0,40,0]) cube([100,100,100]);
          translate([-100,70,0]) cube([100,100,100]);
        }
      }
      translate([0,300,0]) {
        motorAdapterFlangeF3();
      }

      translate([0,220,0]) {
        pcbMount();
      }
    }
  }

  translate([-100,500,0])
  ofenrohr();
} else if (mode == "carriageToClamp") {
  carriageToClamp();
  if ($preview) {
    color("lightblue") {
      translate([100,0,0]) {
        render() difference() {
          carriageToClamp();
          cube([100,100,100]);
          rotate([0,0,45]) cube([100,100,100]);
        }
      }
    }
  }
} else if (mode == "carriageToClampV2") {
  carriageToClampV2();
  if ($preview) {
    color("lightblue") {
      translate([100,0,0]) {
        render() difference() {
          carriageToClampV2();
          cube([100,100,100]);
          rotate([0,0,45]) cube([100,100,100]);
        }
      }
    }
  }
} else if (mode == "motorAdapterFlangeF3") {
  motorAdapterFlangeF3();
} else if (mode == "pcbMount") {
  pcbMount();
  if ($preview) {
    translate([0,-100,0]) pcbMountStalk();
    translate([100,-100,0]) pcbMountStalk(width=40, length=60);
    translate([200,-100,0]) pcbMountStalk(width=50, length=70);
    translate([100,0,0]) pcbMount(width=40, length=60);
    translate([200,0,0]) pcbMount(width=50, length=70, pcbOffset=-5);
  }
} else if (mode == "pcbDoubleMount") {
  pcbDoubleMount();
} else if (mode == "bigPcbLeftMount") {
  bigPcbLeftMount();
} else if (mode == "feetArcaSwiss") {
  feetArcaSwiss();
} else if (mode == "ball_base_mount") {
  ball_base_mount();
} else if (mode == "ringclamp") {
  ringclamp();
} else if (mode == "ofenrohr") {
  ofenrohr();
} else {
  print_view();
}
