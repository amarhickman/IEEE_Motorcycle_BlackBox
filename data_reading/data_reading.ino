#include <Adafruit_LSM6DSOX.h>
#include <math.h>

#define CS1 10 //for gyro
#define CS2 9 // for sd
#define SCK 13
#define MISO 12
#define MOSI 11

#define MAX_TILT_ANGLE 30 //in degrees //subject to change
#define MAX_G_VALUE 6.5 //in gs, subject to change

//states for dictating crash events and what to log
bool crash_state = false; //crash
bool idle_state = true; //not moving
bool normal_state = false; //moving
bool crash_occured = false; //crash toggle

float angle_history;
float g_history;
int history_count;

float angle_avg;
float g_avg;
int history_size = 20; //can be made larger/smaller to control accuracy
// readings are very frequent, maybe this can be much larger

//gyro/accelerometer
Adafruit_LSM6DSOX sox;

//does nothing rn
void writeFile(std::string filename, float deg, float gs)
{

}

//does nothing rn
void appendFile(std::string filename, float deg, float gs)
{

}

//converts gyroscope coordinates to the roll of the gyroscope
float coordToDeg(float x, float y, float z)
{
  //atan2f accounts for signs of x and y
  float rads = atan2f(y,z); //equivalent to arctan(y/z), in rads
  float angle = rads * RAD_TO_DEG; //convert rad to deg using predefined macro
  return angle;
}

//converts accelerometer coordinates to G-forces 
float coordToGs(float x, float y, float z) 
{
  x = std::pow(x,2);
  y = std::pow(y,2);
  z = std::pow(z,2);

  float magnitude = std::sqrt(x+y+z); //magnitude of acceleration
  float gs = magnitude/9.80665; //div by force of gravity
  return gs;
}

// can probably delete this, easier to just get readings in main loop()
float getReading(Adafruit_LSM6DSOX &sensor)
{
  return 1.0;
}

//updates motorcycle state based on readings
void updateState(float angle, float gs)
{
  /*
  idle only when avg stays as 0
  cannot be in multiple states at once
  */

  angle_history += std::abs(angle); //sum of last (history_size) amount of angle values
  g_history += std::abs(gs); //sum of last (history_size) amount of g force values

  if (history_count > history_size) //if we have summed the desired number of values
  {
    //calculate the averages
    angle_avg = (float)(angle_history/history_size);
    g_avg = (float)(g_history/history_size);

    //check for idle
    //can always return to idle
    /* 0 might be too small of a threshold later, anything will set it off into normal 
    later change avg to larger value? 
    */
    if ((angle_avg <= 0) && (g_avg <= 0)) 
    {
      idle_state = true;
      normal_state = false;
      crash_state = false;
    }
    // check for normal
    // if crash has occured, cannot start moving again
    else if (crash_occured == false && ((angle_avg < MAX_TILT_ANGLE) && (g_avg < MAX_G_VALUE)) )
    {
      idle_state = false;
      normal_state = true;
      crash_state = false;
    }
    // check for crash
    // if idle, cannot crash
    else if (idle_state == false && ( (angle_avg >= MAX_TILT_ANGLE) && (g_avg >= MAX_G_VALUE) ) )
    {
      idle_state = true;
      normal_state = false;
      crash_state = true;

      crash_occured = true;
    }
    else //if error, assume crash or assume idle depending on previous state?
    {
      //?
    }
    
    //reset history and avgs to prevent infinite growth
    //otherwise, we can never come back to 0
    angle_history = 0;
    g_history = 0;
    history_count = 0;
    angle_avg = 0;
    g_avg = 0;
  }

  history_count++;

}

void setup() {
  // put your setup code here, to run once:
  Serial.begin(115200);
  while (!Serial)
  {
    delay(10);
  }

  if (!sox.begin_I2C())
  {
    if (!sox.begin_SPI(CS1, SCK, MISO, MOSI))
      {
        Serial.println("Failed to find LSM6DSOX chip");
        while (1){
          delay(10);
        }
      }
  }

  Serial.println("LSM6DSOX Found!");

  sox.setAccelRange(LSM6DS_ACCEL_RANGE_8_G);
  Serial.println("Accelerometer range set to: +-8G");

  sox.setGyroRange(LSM6DS_GYRO_RANGE_250_DPS );
  Serial.println("Gyro range set to: 250 deg/s");

  sox.setAccelDataRate(LSM6DS_RATE_12_5_HZ);
  Serial.println("Accelerometer data rate set to: 12.5 Hz");

  sox.setGyroDataRate(LSM6DS_RATE_12_5_HZ);
  Serial.println("Gyro data rate set to: 12.5 Hz");
}


void loop() {
  // put your main code here, to run repeatedly:
  sensors_event_t accel;
  sensors_event_t gyro;
  sensors_event_t temp;
  sox.getEvent(&accel, &gyro, &temp);

  float gForce = coordToGs(accel.acceleration.x, accel.acceleration.y, accel.acceleration.z);
  float angle = coordToDeg(gyro.gyro.x, gyro.gyro.y, gyro.gyro.z);

  Serial.print("The roll (side-to-side angle; phi): ");
  Serial.println(angle,2);
  Serial.print("The current G-force: ");
  Serial.println(gForce, 2);

  delay(1000);//1 sec delay for testing purposes
  Serial.println(gyro.gyro.x); //testing
  
  //based on state, change logging behavior directly in loop or delegate to other functions (not implemented yet)
  // ex: if crash --> report in log; if idle--> stop logging
  updateState(angle, gForce);

  //state check
  Serial.print("Idle: ");
  Serial.println(idle_state);
  Serial.print("Normal: ");
  Serial.println(normal_state);
  Serial.print("Crash: ");
  Serial.println(crash_state);
  Serial.println("Has crash occured? ");
  Serial.println(crash_occured);

  Serial.println("------------------------------------------");

}
