# HOME-AUTOMATION
🚀This project is been divided into 2 major parts 
  --->Code
  --->Circuit
  --->Firebase 
  
🚀The code part consist of RTOS coding and is written in such a way that only the input must be changed according to the need. The rest is taken care in function part 
    * The number of appliances need to changed according to need 
    * The OUTPUT and INPUT GPIO must be specified according to need
    * WIFI_SSID & WIFI_PASS should be added( prefered wifi Router/modem)
    * The FireBase must be created by the user 
    * The Firebase URL and API_KEY must be entered same as Firebase console created

🚀The Circuit schematic and PCB design is been uploaded

🚀The steps to create the Firebase is given here

Step 1: Create the project

Go to console.firebase.google.com and sign in with a Google account.
Click Create a project (or Add project).
Enter a name, such as home-automation-personal. Firebase will generate a unique project ID from it.
Disable Google Analytics if you don't need it, then click Create project.

Step 2: Create the Realtime Database

In the left menu, click Build > Realtime Database.
Click Create Database.
Choose the location closest to you, then click Next.
Select Start in locked mode, then click Enable.

Your database URL appears at the top of the Data tab. It looks like https://YOUR-PROJECT-default-rtdb.firebaseio.com/. Copy it for your firmware and app.

Step 3: Turn on sign-in

Click Build > Authentication, then Get started.
Open the Sign-in method tab.
Enable Anonymous and save. This is what your ESP32 and App Inventor app used.

For a product you sell, enable Email/Password instead, and avoid anonymous access in production.

Step 4: Set the database rules (testing only)

Go to Realtime Database > Rules.
Replace the rules with the following, then click Publish:
json
{
  "rules": {
    ".read": "auth != null",
    ".write": "auth != null"
  }
}

App Inventor doesn't sign in, so for that app only, you may need ".read": true and ".write": true temporarily. Switch back as soon as possible.

Step 5: Create the data structure

Go to Realtime Database > Data.
Click + next to the root, enter fan, leave the value empty, and click Add.
Click + under fan, enter state, set the type to boolean, set the value to false, and click Add.
Repeat for command under fan.
Repeat steps 2 to 4 for light.

The result should look like this:

fan/
  state: false
  command: false
light/
  state: false
  command: false
  
Step 6: Get your config values

Click the gear icon > Project settings.
Under Your apps, click the web icon (</>) to register an app, then copy the apiKey.
Your database URL is in the Realtime Database Data tab.

Put these in your firmware:

cpp
#define API_KEY "your-apiKey"
#define DB_URL  "https://your-project-default-rtdb.firebaseio.com/"
Important

Your current API key and WiFi password have appeared in this conversation. For the new project, use a new key and change your WiFi password. You can also restrict the API key to the Firebase APIs in Google Cloud Console > APIs & Services > Credentials.

If you tell me whether this is for your own use or for customers, I can give you the matching steps.
