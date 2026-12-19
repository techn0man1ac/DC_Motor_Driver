# BJT/MOSFET DC Motor Driver

This is a fully isolated driver for brushed DC motors. It supplies up to 10 A.

![Real board photo](https://raw.githubusercontent.com/techn0man1ac/DC_Motor_Driver/main/Board/Images/DC_Driver_Board_Photo.jpg "Real board photo")

Specifications:
- Supply voltage (Vin): 10 V to 20 V.
- PWM input: the EN pin. The EN pin is active LOW.
- Maximum PWM frequency: 1 kHz with the PC817 optocoupler, or 10 kHz with the PC123 optocoupler.
- BJT version: 2 A to 4 A. Use TIP122 for Q1 and Q4. Use TIP127 for Q2 and Q3. Use a 5 A fuse for FU1.
- MOSFET version: 7 A to 10 A. Use IRF4905 for Q12 and Q8. Use IRF3205 for Q11 and Q7. Use a 10 A fuse for FU1.

# Video demonstration

https://www.youtube.com/shorts/6-JHy-ymlhs

# Schematic

The schematic shows the BJT version and the MOSFET version.

![Schematic BJTs/MOSFETs_DC_Motor_driver](https://raw.githubusercontent.com/techn0man1ac/DC_Motor_Driver/main/Board/Images/BJTs_MOSFETs_DC_Motor_driver.png "Schematic BJTs/MOSFETs_DC_Motor_driver")

## Driver modes

| Mode | FWD | REV | EN | What happens |
|---|:-:|:-:|:-:|---|
| Forward | 1 | 0 | 0 | The motor turns forward. |
| Reverse | 0 | 1 | 0 | The motor turns in reverse. |
| Brake | 1 | 1 | 0 | Both lower switches turn on. They connect the motor terminals together. A rotating motor stops fast. |
| Coast | 0 | 0 | any | All switches are off. The motor turns freely until it stops. |

- EN is active LOW.
- In Forward and Reverse, a PWM signal on EN controls the motor speed.
- In Brake, a PWM signal on EN controls the braking force.
- When EN is HIGH, the lower switches are off.
- Only the winding resistance of the motor limits the braking current. The braking current can be as high as the stall current. Make sure that the braking current does not exceed the current rating of the board.

# PCB

The PCB is 80.0 mm by 52.2 mm. It has one layer (blue) or two layers.

![PCB_Board_Layers](https://raw.githubusercontent.com/techn0man1ac/DC_Motor_Driver/main/Board/Images/PCB_Board_Layers.png "PCB_Board_Layers")

The minimum track width is 0.254 mm.

![3D_Board](https://raw.githubusercontent.com/techn0man1ac/DC_Motor_Driver/main/Board/Images/3D_Board_Up.png "3D_Board")

3D model:

https://github.com/techn0man1ac/DC_Motor_Driver/tree/main/Board/3D%20model/OBJ_PCB_BJT

PCB and schematic page:

https://oshwlab.com/raznie.podelki/bjt_motordriver

Gerber files:

https://github.com/techn0man1ac/DC_Motor_Driver/tree/main/Board/Gerbers

The project includes a Proteus 8.11 model:

![Proteus 8.11 model](https://raw.githubusercontent.com/techn0man1ac/DC_Motor_Driver/main/Board/Images/Proteus%208%20model.jpg "Proteus 8.11 model")

Arduino code:

https://github.com/techn0man1ac/DC_Motor_Driver/tree/main/Arduino_code

The circuit idea comes from this page:

https://itectec.com/electrical/electronic-bjh-h-bridge-going-in-reverse-but-not-forward-ll-transistor-overheating/
