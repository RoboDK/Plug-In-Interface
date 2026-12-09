/****************************************************************************
**
** Copyright (c) 2015-2026 RoboDK Global.
** Contact: https://robodk.com/
**
** This file is part of the RoboDK API.
**
** Permission is hereby granted, free of charge, to any person obtaining a copy
** of this software and associated documentation files (the "Software"), to deal
** in the Software without restriction, including without limitation the rights
** to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
** copies of the Software, and to permit persons to whom the Software is
** furnished to do so, subject to the following conditions:
**
** The above copyright notice and this permission notice shall be included in all
** copies or substantial portions of the Software.
**
** THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
** IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
** FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
** AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
** LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
** OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
** SOFTWARE.
**
** RoboDK is a registered trademark of RoboDK Global.
**
****************************************************************************/

#ifndef SAMPLEKINEMATICS_H
#define SAMPLEKINEMATICS_H


#if defined(_WIN32)
#define MYLIB_EXPORT __declspec(dllexport)
#define MYLIB_IMPORT __declspec(dllimport)
#else
#define MYLIB_EXPORT
#define MYLIB_IMPORT
#endif



// Define real_T if not already defined by your environment
typedef double real_T;

// Opaque, read-only table with the robot parameters that RoboDK passes to every function (see README.md for its layout).
// RoboDK provides the robot name, number of axes, joint senses, joint limits and base/tool adaptors.
// The DH table is not provided for the robots of the RoboDK library: carry your own model and select it by robot name.
typedef void robot_T;

extern "C" {

/*!
 * \brief SolveFK
 * Calculate the forward kinematics solution: provided a set of joints in mm/deg calculates the pose of the end effector with respect to the robot base (Matrix4x4/pose[16])
 * \param joints
 * robot joints in mm or deg
 * \param pose
 * forward kinematics solution. Values are a 16-double array [nx,ny,nz,0, ox,oy,oz,0, ax,ay,az,0, x,y,z,1]
 * \param ptr_robot
 * pointer to the robot parameters, if any
 * \return returns 1 if the solution is valid, returns 0 if there is no solution (such as joints out of limits), return -1 if we want to use the default/generic forward kinematics of RoboDK
 */
MYLIB_EXPORT int SolveFK(const real_T *joints, real_T pose[16], const robot_T *ptr_robot);


/*!
 * \brief SolveFK_CAD
 * Calculate the forward kinematics solution including the poses for all joints: this function is similar to SolveFK but it is used to display the 3D model.
 * \param joints
 * robot joints (in mm or deg)
 * \param pose
 * forward kinematics solution. Values are a 16-double array [nx,ny,nz,0, ox,oy,oz,0, ax,ay,az,0, x,y,z,1]
 * \param joint_poses
 * array of poses packed as a multiple of 16*nposes
 * \param max_poses
 * number of poses available or that must be set
 * \param ptr_robot
 * pointer to the robot parameters, if any.
 * \return Returns 1 if the solution is valid, returns 0 if there is no solution (such as joints out of limits), return -1 if we want to use the default/generic forward kinematics of RoboDK
 */
MYLIB_EXPORT int SolveFK_CAD(const real_T *joints, real_T pose[16], real_T *joint_poses, int max_poses, const robot_T *ptr_robot);


/*!
 * \brief Calculate the inverse kinematics solution: calculates the robot joints given the pose of the robot flange with respect to the robot base
 * \param pose
 * pose of the robot. Values are a 16-double array [nx,ny,nz,0, ox,oy,oz,0, ax,ay,az,0, x,y,z,1]
 * \param joints
 * robot joints solution in mm or deg
 * \param joints_all
 * list of optional solutions in mm or deg as a 12*n_solutions array (it should include the joints solution)
 * \param max_solutions
 * maximum number of solution. This is the size of the joints_all solutions buffer. For example, if max_solutions is 8, you can provide up to 8 valid solutions (8x12 array)
 * \param joints_approx
 * These joints hold the current robot joints. This can be used as a hint to obtain or choose a solution.
 * \param ptr_robot
 * pointer to the robot parameters, if any.
 * \return returns the number of valid solutions (equal or less than max_solutions), if any. Returns 0 if there is no solution (for example: target out of reach), return -1 if we want to use the default iterative solution provided by RoboDK
 */
MYLIB_EXPORT int SolveIK(const real_T pose[16], real_T *joints, real_T *joints_all, int max_solutions, const real_T *joints_approx, const robot_T *ptr_robot);


/*!
 * \brief Returns the RLF flags for a set of joint values(rear/front, Lower/upper, Flip/non-flip)
 * \param joints
 * robot joints in deg or mm
 * \param config
 * robot configuration flags (0 or 1). For example, for Front, Upper arm and Flip (J5<0) we should return [0,0,1]
 * \param ptr_robot
 * pointer to the robot parameters, if any.
 * \return returns 1 to use the provided configuration flags, return -1 to let RoboDK calculate the default configuration flags
 */
MYLIB_EXPORT int Joints2Config(const real_T *joints, real_T config[3], const robot_T *ptr_robot);


}




#endif // SAMPLEKINEMATICS_H
